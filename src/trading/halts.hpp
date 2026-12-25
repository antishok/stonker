#pragma once
#include "trading/numbers.hpp"
#include "stonker_log.hpp"
#include <functional>

// Only explicit broker messages change this state. A quiet book is not a halt.
struct HaltState {
    enum Kind { Open, General, Volatility, Unspecified };
    Kind kind = Open;
    uint64_t since = 0, resumed = 0;
    int auction = 0;
    bool liveAuction = true;
    double indicative = 0;
    string symbol;
    bool active() const { return kind != Open; }
    bool visible(uint64_t now) const {
        return active() || (resumed && now >= resumed && now - resumed < 10000);
    }
    string reason() const {
        return kind == General ? "Regulatory" : kind == Volatility ? "Volatility" : "";
    }
    uint64_t elapsed(uint64_t now) const {
        auto end = active() ? now : resumed;
        return end >= since ? end - since : 0;
    }
    string duration(uint64_t now) const {
        auto seconds = elapsed(now) / 1000;
        return to_string(seconds / 60) + ":" + (seconds % 60 < 10 ? "0" : "") + to_string(seconds % 60);
    }
    string banner(uint64_t now) const {
        if (!active())
            return "RESUMED";
        string text = "HALTED";
        if (!reason().empty())
            text += "  " + reason();
        text += "  " + duration(now);
        if (indicative > 0)
            text += "    Indicative $" + price(indicative);
        return text;
    }
};
struct HaltMonitor {
    struct Subscription {
        int contract;
        string symbol;
        bool last = false, marker = false;
        int dataType = 0;
    };
    map<int, Subscription> sources;
    map<int, HaltState> states;
    map<int, int> auctions;
    function<void(int, const HaltState &, string, uint64_t)> record, autoRecord;
    const HaltState &get(int con) const {
        static const HaltState empty;
        auto it = states.find(con);
        return it == states.end() ? empty : it->second;
    }
    void watch(int req, int con, const string &symbol, bool last = false) {
        sources[req] = {con, symbol, last};
    }
    void emit(int con, const HaltState &h, string event, uint64_t now) {
        stonkerLog.add(event + " " + h.symbol + " conId=" + to_string(con) + " " + h.reason() +
                     " elapsedMs=" + to_string(h.elapsed(now)) +
                     (h.indicative > 0 ? " indicative=" + price(h.indicative) : ""));
        if (autoRecord) autoRecord(con, h, event, now);
        if (record)
            record(con, h, event, now);
    }
    template <class Engine> void cancelAuction(Engine &e, HaltState &h) {
        if (h.auction) {
            auctions.erase(h.auction);
            e.send(2, wire::i(1, h.auction));
            h.auction = 0;
        }
        h.indicative = 0;
    }
    template <class Engine> void forget(Engine &e, int req, bool handoff = false) {
        auto it = sources.find(req);
        if (it == sources.end())
            return;
        int con = it->second.contract;
        sources.erase(it);
        if (handoff || !states.count(con))
            return;
        for (auto &[id, s] : sources)
            if (s.contract == con)
                return;
        cancelAuction(e, states.at(con));
        states.erase(con);
    }
    template <class Engine> void change(Engine &e, Subscription &s, HaltState::Kind kind, uint64_t now) {
        int con = s.contract;
        if (!con || kind == get(con).kind)
            return;
        auto &h = states[con];
        if (kind == HaltState::Open) {
            cancelAuction(e, h);
            h.resumed = now;
            emit(con, h, "RESUMED", now);
            h.kind = kind;
            return;
        }
        if (h.active()) {
            if (kind == HaltState::Unspecified)
                return;
            h.kind = kind;
            emit(con, h, "HALT_TYPE", now);
            return;
        }
        h = {};
        h.symbol = s.symbol;
        h.since = now;
        h.kind = kind;
        emit(con, h, "HALTED", now);
        // Request an isolated auction stream only during a halt. Missing
        // auction permissions must not interfere with the trading feed.
        h.auction = ++e.seq;
        auctions[h.auction] = con;
        e.send(1, wire::i(1, h.auction) + wire::s(2, wire::stock(s.symbol, "SMART", con)) +
                      wire::s(3, "mdoff,225"));
    }
    void auctionPrice(int con, double px, uint64_t now) {
        if (!get(con).active())
            return;
        auto &h = states.at(con);
        double next = px > 0 && px < 1e7 ? px : 0;
        if (next == h.indicative)
            return;
        h.indicative = next;
        emit(con, h, next ? "INDICATIVE" : "INDICATIVE_CLEARED", now);
    }
    template <class Engine> bool receive(Engine &e, int id, int req, wire::Msg &m, uint64_t now) {
        if (req <= 0)
            return false;
        auto auction = auctions.find(req);
        if (auction != auctions.end()) {
            int con = auction->second;
            if (id == 58) {
                states.at(con).liveAuction = m.n(2) == 1;
                if (!states.at(con).liveAuction)
                    auctionPrice(con, 0, now);
            }
            if (id == 1 && m.n(2) == 35 && get(con).liveAuction)
                auctionPrice(con, m.real(3), now);
            if (id == 4) {
                stonkerLog.add("Auction " + get(con).symbol + " IB " + to_string(m.n(3)));
                auctionPrice(con, 0, now);
            }
            return true;
        }
        if (id != 45 && id != 1 && id != 99 && id != 58)
            return false;
        auto it = sources.find(req);
        if (it == sources.end())
            return false;
        auto &s = it->second;
        if (id == 58)
            s.dataType = m.n(2);
        if (s.dataType > 1)
            return false;
        if (!s.last && id == 1 && m.n(2) == 35)
            auctionPrice(s.contract, m.real(3), now);
        if (!s.last && (id == 45 || id == 1) && m.n(2) == 49) {
            double v = m.real(3);
            if (v == 0 || v == 1 || v == 2)
                change(e, s, HaltState::Kind(int(v)), now);
        }
        if (s.last && id == 99 && m.n(2) == 1) {
            wire::Msg tick(m.t(3)), flags(tick.t(2));
            bool zero = tick.real(3) == 0 && decimal(tick.t(4)) == 0;
            if (zero && flags.n(1))
                change(e, s, HaltState::Unspecified, now);
            else if (zero && s.marker)
                change(e, s, HaltState::Open, now);
            s.marker = zero && flags.n(1);
        }
        return false;
    }
};
