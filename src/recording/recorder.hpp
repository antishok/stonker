#pragma once
#include "recording/writer.hpp"
#include "trading/engine.hpp"
#include <memory>
#include <array>

namespace recording {
inline string actionFields(const Row &r) {
    return to_string(r.id) + "\t" + clean(r.side) + "\t" + shares(r.qty) + "\t" +
           fmt(r.limit, 6) + "\t" + clean(r.route) + "\t" + clean(r.status) +
           "\t" + shares(r.filled) + "\t" + shares(r.left) + "\t" + fmt(r.avg, 8) +
           "\t" + clean(r.held) + "\t" +
           (r.source.empty() ? "existing" : r.source) + "\t" + shares(r.base);
}
struct Feed {
    string symbol, issue;
    double increment=0;
    int lookup = 0, matches = 0, con = 0, book = 0, last = 0, minute = 0, fine = 0, type = 0;
    uint64_t added = 0, updates = 0, trades = 0, recent = 0;
    bool pending = false, quiet = false, sawBid = false, sawAsk = false;
    wire::Restriction nt;
    LastPrint print;
    int64_t brokerMs=0;
    string venues;
    string state() const {
        if (!issue.empty())
            return issue;
        if (!book)
            return "Resolving";
        if (pending)
            return "Last pacing";
        if (type == 3 || type == 4)
            return "DELAYED";
        if (type == 2)
            return "FROZEN";
        if (type != 1)
            return "Unconfirmed";
        if (!updates)
            return "Waiting L1";
        if (!sawBid || !sawAsk)
            return "Need bid/ask";
        if (quiet)
            return "Quiet";
        return trades ? "Live" : "No trades yet";
    }
};
struct Display {
    vector<Feed> feeds;
    string status = "Connect to TWS or Gateway and enter up to three tickers.", folder;
    uint64_t start = 0, elapsed = 0, actions = 0;
    bool monitorOnly = false, scannerSession = false;
    bool wantsFlash() const { return alarm && !scannerSession; }
    bool busy = false, running = false, alarm = false, pcStart = false;
};
class Recorder {
    Engine &e;
    unique_ptr<Writer> writer;
    uint64_t nextUpdate = 0;
    string ending;
    void action(const Row &r, const string &what) {
        if(!writer)return;
        for (auto &f : d.feeds)
            if (f.symbol == r.symbol || (f.con && f.con == r.con)) {
                writer->push(0, f.symbol, what,
                             actionFields(r));
                ++d.actions;
                break;
            }
    }
    void recordHalt(int con, const HaltState &h, const string &event, uint64_t now) {
        if(!writer)return;
        for (const auto &f : d.feeds)
            if (f.book && f.con == con) {
                writer->push(-1, f.symbol, event,
                             h.reason() + "\t" + to_string(h.elapsed(now)) + "\t" +
                                 (h.indicative > 0 ? fmt(h.indicative, 6) : ""));
                return;
            }
    }
    void subscribe(Feed &f, uint64_t now) {
        using namespace wire;
        auto contract = s(2, stock(f.symbol, "SMART", f.con));
        f.book = ++e.seq;
        e.halts.watch(f.book, f.con, f.symbol);
        const auto &current = e.halts.get(f.con);
        if (current.active())
            recordHalt(f.con, current, "ALREADY_HALTED", now);
        // Force a live request only for this stream, then restore the ticket's fallback.
        e.send(59, i(1, 1));
        e.send(1, i(1, f.book) + contract);
        e.send(59, i(1, 3));
        f.pending = true;
        if (e.canLast(f.con, now)) {
            f.last = e.acquireLast(f.con, f.symbol, now);
            f.pending = false;
        }
        // Same pre-roll as the pullback strategy. Keep it distinct from live ticks.
        auto history = [&](int &key, string interval, string duration) {
            key = ++e.seq;
            e.send(20, i(1, key) + contract + s(4, interval) + s(5, duration) + i(6, 0) +
                           s(7, "TRADES") + i(8, 2));
        };
        history(f.minute, "1 min", "2 D");
        history(f.fine, "5 secs", "3600 S");
        Row r;
        r.symbol = f.symbol;
        r.base = e.pos.count(f.con) ? e.pos.at(f.con) : 0;
        action(r, "position");
    }
    void capture(int id, int req, const string &data, wire::Msg &m, uint64_t now) {
        // Do not persist unrelated account or order messages even on numeric ID collisions.
        if (req <= 0)
            return;
        switch (id) {
        case 1:
        case 2:
        case 4:
        case 10:
        case 17:
        case 21:
        case 45:
        case 46:
        case 47:
        case 52:
        case 57:
        case 58:
        case 81:
        case 90:
        case 99:
        case 108:
            break;
        default:
            return;
        }
        for (auto &f : d.feeds) {
            const char *stream = req == f.lookup   ? "contract"
                                 : req == f.book   ? "l1"
                                 : req == f.last   ? "last"
                                 : req == f.minute ? "1min"
                                 : req == f.fine   ? "5sec"
                                                   : nullptr;
            if (!stream)
                continue;
            if(tap)f.brokerMs=e.broker.ms(now);
            if (id == 4) {
                int code = m.n(3);
                if(writer)writer->push(id, f.symbol, stream, wire::i(1, req) + wire::i(3, code),-1,now,f.brokerMs);
                if(tap)tap(f,id,data,m,now);
                if (code != 2188 && code != 2104 && code != 2106 && code != 2158) {
                    f.issue = string(stream) + " IB " + to_string(code);
                    stonkerLog.add("Recorder " + f.symbol + " " + f.issue);
                }
                return;
            }
            if(writer)writer->push(id, f.symbol, stream, data,-1,now,f.brokerMs);
            if (req == f.lookup && id == 10) {
                wire::Msg c(m.t(2));
                ++f.matches;
                if (c.t(2) == f.symbol && c.t(3) == "STK" && c.t(10) == "USD")
                    f.con = c.n(1);
                f.venues=wire::Msg(m.t(3)).t(4);
                f.nt=wire::restriction(m.t(3));
                f.increment=decimal(wire::Msg(m.t(3)).t(2),0);
            }
            if (req == f.lookup && id == 52 && !f.book) {
                if (f.matches != 1 || f.con <= 0)
                    f.issue = "Check ticker";
                else if (tap && f.nt)
                    f.issue = f.nt.label;
                else
                    subscribe(f, now);
            }
            if (req == f.book && id == 58)
                f.type = m.n(2);
            if (req == f.book && (id == 1 || id == 2)) {
                if (id == 1 && m.real(3) > 0) {
                    if (m.n(2) == 1)
                        f.sawBid = true;
                    if (m.n(2) == 2)
                        f.sawAsk = true;
                }
                ++f.updates;
                f.recent = now;
                if (m.n(2) >= 66 && m.n(2) <= 76)
                    f.type = 3;
            }
            if (req == f.last && id == 99 && m.n(2) == 1) {
                f.print=LastPrint::decode(m,f.print.serial+1);
                if (f.print.price > 0 && f.print.size > 0)
                    ++f.trades;
                f.recent = now;
            }
            if(tap)tap(f,id,data,m,now);
            if (id == 108 && req == f.minute)
                f.minute = 0;
            if (id == 108 && req == f.fine)
                f.fine = 0;
            return;
        }
    }

    string coverage;
    string validatedNames(const vector<string> &symbols) const {
        if (symbols.empty() || symbols.size() > (tap ? 10u : 3u))
            return {};
        string names;
        for (auto &sym : symbols) {
            if (sym.empty() || sym.size() > 12 ||
                sym.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789. ") != string::npos ||
                contains(names, sym))
                return {};
            if (sym.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") == string::npos)
                return {};
            if (!names.empty())
                names += ",";
            names += sym;
        }
        return names;
    }
    static string summarize(const Feed &f) {
        return "symbol=" + f.symbol + " conId=" + to_string(f.con) +
                       " l1=" + to_string(f.updates) + " trades=" + to_string(f.trades) +
                       " type=" + to_string(f.type) + " feed=" + f.state() + "\n";
    }
    void unsubscribe(const Feed &f) {
        if (f.book) {
            e.halts.forget(e, f.book);
            e.send(2, wire::i(1, f.book));
        }
        if (f.last)
            e.releaseLast(f.last);
        for (int h : {f.minute, f.fine})
            if (h)
                e.send(25, wire::i(1, h));
    }
    void setFeeds(const vector<string> &symbols, uint64_t now) {
        vector<Feed> next;
        for (const auto &sym : symbols) {
            auto it = find_if(d.feeds.begin(), d.feeds.end(),
                              [&](const Feed &f) { return f.symbol == sym; });
            if (it != d.feeds.end())
                next.push_back(*it);
            else {
                Feed f;
                f.symbol = sym;
                f.added = now;
                next.push_back(f);
            }
        }
        for (const auto &f : d.feeds)
            if (find(symbols.begin(), symbols.end(), f.symbol) == symbols.end()) {
                coverage += summarize(f);
                unsubscribe(f);
            }
        d.feeds.swap(next);
        for (auto &f : d.feeds) {
            if (f.lookup)
                continue;
            for (const auto &r : e.rows)
                if (!r.done && r.client == Engine::client && r.symbol == f.symbol)
                    action(r, "working");
            f.lookup = ++e.seq;
            e.send(9, wire::i(1, f.lookup) + wire::s(2, wire::stock(f.symbol, "SMART")));
        }
    }

  public:
    function<void(const Feed &,int,const string &,wire::Msg &,uint64_t)> tap;
    void scannerStep(uint64_t now,int64_t brokerMs,const string &detail){
        if(writer && tap && d.running)writer->push(-4,"","",detail,-1,now,brokerMs);
    }
    void scannerEvent(const string &symbol,const string &kind,const string &text){
        if(writer && tap && d.running)writer->push(-3,symbol,kind,clean(text));
    }
    Display d;
    explicit Recorder(Engine &engine) : e(engine) {}
    void start(const vector<string> &symbols, const string &directory, uint64_t now, bool record=true) {
        if (writer || d.busy)
            return;
        d = Display{};
        d.scannerSession = bool(tap);
        d.alarm = true;
        if (!e.ready()) {
            d.status = "Connect before recording.";
            return;
        }
        d.status = tap ? "Invalid scanner symbols." : "Choose one to three distinct USD stock tickers.";
        auto names = validatedNames(symbols);
        // A scanner session can be idle while still collecting ranking decisions.
        if (names.empty() && !(tap && symbols.empty()))
            return;
        d.monitorOnly=!record;
        if(record)try {
            const auto pc = BrokerClock::pcUs();
            const bool synced = e.broker.fresh(now);
            d.pcStart = !synced;
            const auto epoch = synced ? e.broker.ms(now) * 1000 : pc;
            const string source = synced ? (e.broker.coarse ? "ibkr_sec" : "ibkr_ms") : "pc";
            string timing = "clock_source=" + source + "\nstart_pc_utc_us=" + to_string(pc) +
                            "\nclock_offset_us=" + to_string(epoch - pc) + "\n";
            if (synced)
                timing += "clock_rtt_ms=" + to_string(e.broker.rtt) +
                          "\nclock_age_ms=" + to_string(now - e.broker.sampled) + "\n";
            writer = make_unique<Writer>(fs::path(directory) / "Recordings",
                                         "symbols=" + names + "\napi=" + to_string(e.protocol) +
                                             (tap?"\nscanner=1\ndispatch=1":"") + "\nmode=" + (e.live ? "live" : "paper") + "\n" + timing,
                                         epoch);
        } catch (...) {
            d.status = "Cannot start recording writer.";
            return;
        }
        if(writer)d.folder = writer->folder;
        d.start = now;
        nextUpdate = now;
        d.busy = d.running = true;
        d.alarm = false;
        d.status = record?"Opening recording files...":"Monitoring without recording";
        stonkerLog.add(string(record?"Recording ":"Monitoring ") + names + " " + d.folder);
        e.capture = [this](int id, int req, const string &data, wire::Msg &m, uint64_t t) {
            capture(id, req, data, m, t);
        };
        e.halts.record = [this](int con, const HaltState &h, string event, uint64_t now) {
            recordHalt(con, h, event, now);
        };
        e.recordAction = [this](const Row &r, const string &what) { action(r, what); };
        setFeeds(symbols, now);
    }
    void change(const vector<string> &symbols, uint64_t now) {
        if (!d.running || !e.ready())
            return;
        auto names = validatedNames(symbols);
        // A scanner session can be idle while still collecting ranking decisions.
        if (names.empty() && !(tap && symbols.empty()))
            return;
        string current;
        for (const auto &f : d.feeds)
            current += (current.empty() ? "" : ",") + f.symbol;
        if (current == names)
            return;
        if(writer)writer->changeSymbols(names);
        stonkerLog.add(string(writer?"Recording tickers ":"Monitoring tickers ") + names);
        setFeeds(symbols, now);
        nextUpdate = now;
    }
    void stop(string why, bool connected = true) {
        if (!d.running)
            return;
        e.capture = {};
        e.recordAction = {};
        e.halts.record = {};
        d.running = false;
        ending = why;
        d.status = "Finishing files...";
        for (auto &f : d.feeds) {
            coverage += summarize(f);
            if (connected)
                unsubscribe(f);
        }
        if(writer)writer->close(why, std::move(coverage));
        else d=Display{};
        coverage.clear();
    }
    bool update(uint64_t now) {
        if (!writer && !d.running)
            return false;
        if (writer && d.running && (writer->failed || writer->overflow))
            stop("writer error");
        if (writer && !d.running && writer->finished) {
            d.busy = false;
            d.alarm = writer->failed || writer->overflow || ending != "manual";
            d.status = writer->failed       ? "File error. Check permissions and free disk space."
                       : writer->overflow   ? "Writer overrun. Recording incomplete."
                       : ending == "manual" ? "Saved"
                                            : "Stopped on disconnect. Saved through last callback.";
            for (auto &f : d.feeds)
                if (!f.issue.empty() || f.type != 1 || !f.sawBid || !f.sawAsk || !f.trades) {
                    if (!d.alarm)
                        d.status = "Saved. Check feed coverage below.";
                    d.alarm = true;
                }
            stonkerLog.add("Recording " + d.folder + " " + d.status);
            writer.reset();
            return true;
        }
        if (!d.running || now < nextUpdate)
            return false;
        nextUpdate = now + 250;
        d.elapsed = now - d.start;
        d.alarm = false;
        for (auto &f : d.feeds) {
            if (f.pending && e.canLast(f.con, now)) {
                f.last = e.acquireLast(f.con, f.symbol, now);
                f.pending = false;
            }
            f.quiet = f.recent && now - f.recent > 15000;
            if (!f.issue.empty() || f.type > 1 ||
                (now - f.added > 15000 && (f.type != 1 || !f.trades || !f.sawBid || !f.sawAsk || f.quiet)))
                d.alarm = true;
        }
        if (writer && writer->opened)
            d.status = d.alarm ? "Recording   /   Check feed coverage" : "Recording";
        return true;
    }
};
} // namespace recording
