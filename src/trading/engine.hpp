#pragma once
#include "trading/halts.hpp"
#include "ibkr/clock.hpp"
#include "automation/performance.hpp"
#include "stonker_log.hpp"
#include "trading/trade_log.hpp"
#include <functional>
#include <cctype>
#include <ctime>

inline string appVersion = "unknown";

inline bool contains(const string &csv, const string &val) {
    return !val.empty() && ("," + csv + ",").find("," + val + ",") != string::npos;
}
struct Ticket {
    string side, error;
    int qty = 0;
    double px = 0;
    bool manual = false;
};
struct Row {
    int counted = 0, tradeGroup = -1;
    double fees = 0, feeShares = 0;
    bool feePending() const { return filled > feeShares + 1e-7; }
    double countedValue = 0;
    int id = -1, client = -1, con = 0;
    string symbol, side, status, route, stamp, perm;
    double qty = NAN, filled = 0, left = NAN, limit = NAN, avg = NAN, base = NAN;
    bool done = false;
    string held, reported, source, rejection;
    bool restored = false, inferredQty = false;
    uint64_t completedAt = 0, lastExecution = 0;
    int executionOrder = -1;
    uint64_t historyTime() const { return completedAt ? completedAt : lastExecution; }
};
// TWS times can have a space, two spaces or a dash after the date, plus a zone suffix.
inline uint64_t orderTime(const string &text) {
    uint64_t result = 0;
    int digits = 0;
    for (char c : text) {
        if (c >= '0' && c <= '9') {
            result = result * 10 + (c - '0');
            if (++digits == 14)
                return result;
        } else if (c != ' ' && c != '-' && c != ':')
            break;
    }
    return digits == 12 ? result * 100 : 0;
}
// Price diagnostics only. Never include order, account or session credentials.
struct QuoteReport {
    uint64_t started = 0, attemptStart = 0, lastHistory = 0;
    int retries = 0, historyRequests = 0, ignoredTicks = 0;
    bool initialFarm = false, firstBook = false, unconfirmedLogged = false;
    string attempts;
    int messages = 0, prices = 0, usable = 0, barReq = -1;
    map<int, int> ids, errors, types;
    map<int, double> fields;
    double barClose = NAN;
    long long stamp = 0;
    string historyState = "idle";
    string barTime() const {
        if (stamp <= 0)
            return "--";
        time_t t = static_cast<time_t>(stamp);
        auto tm = gmtime(&t);
        char out[48]{};
        if (!tm || !strftime(out, sizeof out, "%Y-%m-%d %H:%M UTC", tm))
            return "--";
        return out;
    }
};
// Decode the nested IB Last and attributes once, before scanner fan-out.
struct LastPrint {
    int64_t time=0;
    double price=0, size=0;
    bool excluded=false;
    uint64_t serial=0;
    static LastPrint decode(wire::Msg &outer,uint64_t serial=0) {
        wire::Msg x(outer.t(3)), attr(x.t(2));
        return {int64_t(x.ints[1]),x.real(3),decimal(x.t(4)),bool(attr.n(1)||attr.n(2)),serial};
    }
};
struct Market {
    string symbol, venues;
    wire::Restriction nt;
    int feed = -1, con = 0, type = 0;
    double previousClose = NAN, bid = NAN, ask = NAN, last = NAN, tick = 0;
    uint64_t bt = 0, at = 0;
    int bidShares = 0, askShares = 0;
    uint64_t bidRevision = 0;
    static int displayed(double size) {
        return size > 0 && isfinite(size) ? int(min(size, 1e9)) : 0;
    }
    bool book() const { return bid > 0 && ask >= bid && isfinite(ask); }
    bool liveBook() const { return type == 1 && book(); }
    void clearPrices() {
        previousClose = bid = ask = last = NAN;
        bt = at = 0;
        bidShares = askShares = 0;
        ++bidRevision;
    }
    string feedLabel() const {
        switch (type) {
        case 1:
            return "LIVE";
        case 2:
            return "FROZEN";
        case 3:
            return "DELAYED";
        case 4:
            return "DELAYED FROZEN";
        default:
            return type ? "UNKNOWN " + to_string(type) : "UNCONFIRMED";
        }
    }
    void setType(int nextType) {
        if (type != nextType) {
            // A late or repeated callback must not erase the first delayed ticks.
            // Never carry a non-live price across a promotion to a live feed.
            if (type != 0 && !((type == 3 || type == 4) && (nextType == 3 || nextType == 4)))
                clearPrices();
            type = nextType;
        }
    }
    // A live size callback updates only its own existing price level.
    void applySize(wire::Msg &m, uint64_t now) {
        auto field = m.ints.find(2);
        if (type != 1 || field == m.ints.end() || (field->second != 0 && field->second != 3))
            return;
        double size = decimal(m.t(3));
        if (field->second == 0 && bid > 0 && isfinite(bid)) {
            int next = displayed(size);
            if (bidShares != next)
                ++bidRevision;
            bidShares = next;
            if (size > 0)
                bt = now;
        }
        if (field->second == 3 && ask > 0 && isfinite(ask)) {
            askShares = displayed(size);
            if (size > 0)
                at = now;
        }
    }
    void applyTick(int field, double v, uint64_t now, double size = 0) {
        if (field == 66 || field == 67 || field == 68 || field == 75) {
            if (type != 3 && type != 4)
                setType(type == 2 ? 4 : 3);
            field = field == 66 ? 1 : field == 67 ? 2 : field == 68 ? 4 : 9;
        }

        if (!(v > 0))
            v = NAN;
        switch (field) {
        case 9:
            previousClose = v;
            break;
        case 1:
            if (v != bid || bidShares != displayed(size))
                ++bidRevision;
            bidShares = displayed(size);
            bid = v;
            bt = now;
            break;
        case 2:
            askShares = displayed(size);
            ask = v;
            at = now;
            break;
        case 4:
            last = v;
            break;
        }
    }
};
struct Position : Market {
    int pnlReq = -1;
    double average = NAN, day = NAN, pnlShares = NAN, value = NAN, finalDay = NAN, savedLast = NAN;
    double marketValue(double qty, double px) const {
        if (qty == 0)
            return 0;
        if (qty == pnlShares && isfinite(value))
            return value;
        return stockUSD ? qty * px : NAN;
    }
    string dayText(double qty) const {
        return (isfinite(day) && pnlShares != qty ? "~" : "") + fmt(day);
    }
    int request = -1, matches = 0;
    bool closed = false, stockUSD = false, qualified = false;
    string security, currency;
};
struct Engine : Market {
    HaltMonitor halts;
    static constexpr int client = 37;
    autom::Display automation;
    // The ticket and controller share one subscription until the ticket moves away.
    Market pinned;
    const Market &autoMarket() const { return pinned.con ? pinned : static_cast<const Market &>(*this); }
    bool managedContract(int key) const {
        return automation.active && key > 0 && autoMarket().con == key;
    }
    bool managedRow(const Row &r) const {
        return managedContract(r.con) || (automation.active && r.symbol == autoMarket().symbol);
    }
    function<void(int, const string &, uint64_t)> observe;
    function<bool(int, int, const string &)> historyReply;
    function<void(string)> transmit;
    function<void(int, int, const string &, wire::Msg &, uint64_t)> capture;
    // Separate taps allow the manual recorder to start or stop independently.
    decltype(capture) autoCapture;
    function<void(const Row &, const string &)> recordAction, autoAction;
    void actionEvent(const Row &r, const string &kind) {
        if (autoAction && r.client == client) autoAction(r, kind);
        if (recordAction && r.client == client)
            recordAction(r, kind);
    }
    // Status and execution messages can describe the same cumulative fill.
    void automationFill(Row &r, double cumulative, double average) {
        if (!automation.active || !automation.exposed || automation.shadow ||
            automation.firstOrder < 0 || r.id < automation.firstOrder || r.source != "automation" ||
            r.client != client || r.con != autoMarket().con ||
            !(cumulative > r.counted && cumulative <= r.qty && cumulative <= 1000000) ||
            trunc(cumulative) != cumulative || !(average > 0 && isfinite(average)))
            return;
        double value = average * cumulative;
        int count = int(cumulative) - r.counted;
        double px = (value - r.countedValue) / count;
        if (!(px > 0 && isfinite(px)))
            return;
        stonkerLog.add("Automation " + r.symbol + " fill order=" + to_string(r.id) + " side=" + r.side +
                       " shares=" + to_string(count) + " price=" + fmt(px, 8) +
                       " cumulative=" + shares(cumulative) + " average=" + fmt(average, 8));
        r.tradeGroup = automation.firstOrder;
        automation.stats().group = r.tradeGroup;
        automation.stats().fill(r.side == "BUY", count, px, r.symbol, autom::localStamp(time(nullptr)));
        r.counted = int(cumulative);
        r.countedValue = value;
    }
    void reportOrder(Row &r, const string &kind) {
        string line = "Order " + r.symbol + " id=" + to_string(r.id) + " status=" + r.status +
                      " filled=" + shares(r.filled) + " left=" + shares(r.left) +
                      " avg=" + logNumber(r.avg) + " side=" + r.side +
                      " source=" + (r.source.empty() ? "existing" : r.source) +
                      (r.held.empty() ? "" : " whyHeld=" + brokerText(r.held, account));
        if (r.reported == line)
            return;
        r.reported = line;
        stonkerLog.add(line + " via=" + kind);
        if (kind != "executionHistory")
            actionEvent(r, kind);
    }

    // Automation and recording share one Last request per contract.
    struct LastFeed {
        int id = 0, users = 0;
        uint64_t since = 0;
    };
    map<int, LastFeed> lastFeeds;
    bool canLast(int contract, uint64_t now) const {
        auto it = lastFeeds.find(contract);
        return it == lastFeeds.end() || it->second.users || now >= it->second.since + 16000;
    }
    int acquireLast(int contract, const string &name, uint64_t now) {
        using namespace wire;
        auto &f = lastFeeds[contract];
        if (!f.users) {
            f.id = ++seq;
            f.since = now;
            halts.watch(f.id, contract, name, true);
            send(97,
                 i(1, f.id) + s(2, stock(name, "SMART", contract)) + s(3, "Last") + i(4, 0) + i(5, 0));
        }
        ++f.users;
        return f.id;
    }
    void releaseLast(int id) {
        for (auto &[conId, f] : lastFeeds)
            if (f.id == id && f.users && !--f.users) {
                halts.forget(*this, id);
                send(98, wire::i(1, id));
            }
    }
    uint64_t selection = 0;
    bool live = false, armed = false, synced = false, positions = false, orders = false, history = false,
         subscribed = false;
    string account, expected, notice = "Connect to IB Gateway or TWS.", today;
    int next = -1, seq = 100000000, lookup = -1, matches = 0;

    string feedIssue, keyReport;
    uint64_t keyRevision = 0, keyTime = 0;
    bool marketFarmSeen = false, historyFarmSeen = false;
    int protocol = 0;
    BrokerClock broker;
    void syncClock(uint64_t now) {
        if (!ready())
            return;
        if (int request = broker.poll(now)) {
            if (request == 49)
                stonkerLog.add("Clock: no valid millisecond reply, requesting seconds");
            send(request);
        }
    }
    QuoteReport quotes;
    string report(uint64_t now = 0) const {
        string r = "stonker " + appVersion + " / API v" + to_string(protocol) + (live ? " / live" : " / paper") +
                   " / " + symbol + " conId=" + to_string(con) + " SMART USD";
        r += "\r\nClock: " + broker.label(now ? now : broker.sampled) + " RTT=" + to_string(broker.rtt) +
             "ms";
        r += "\r\nStream " + to_string(feed) + " / " + feedLabel() +
             " / messages=" + to_string(quotes.messages) + " prices=" + to_string(quotes.prices) +
             " positive=" + to_string(quotes.usable);
        auto counts = [&](string key, const map<int, int> &m) {
            r += "\r\n" + key;
            if (m.empty())
                r += " none";
            for (auto [id, n] : m)
                r += " " + to_string(id) + "x" + to_string(n);
        };
        r += "\r\nFarm 2104 at first request=" + to_string(quotes.initialFarm) +
             " now=" + to_string(marketFarmSeen) + " 2106=" + to_string(historyFarmSeen);
        r += "\r\nRetries=" + to_string(quotes.retries) +
             " history requests=" + to_string(quotes.historyRequests) +
             " other price IDs=" + to_string(quotes.ignoredTicks);
        if (!quotes.attempts.empty())
            r += "\r\nEarlier streams (id/messages/prices)" + quotes.attempts;
        counts("Messages", quotes.ids);
        counts("Feed types", quotes.types);
        r += "\r\nPrice fields";
        if (quotes.fields.empty())
            r += " none";
        for (auto [k, v] : quotes.fields)
            r += " " + to_string(k) + "=" + fmt(v, 4);
        r += "\r\nBid " + price(bid) + " ask " + price(ask) + " last " + price(last) + " previous " +
             price(previousClose);
        r += "\r\n1m history " + quotes.historyState + " " + price(quotes.barClose) + " " +
             quotes.barTime();
        counts("IB codes", quotes.errors);
        return r;
    }
    string streamInfo() const {
        return symbol + " req=" + to_string(feed) + " " + feedLabel() +
               " ticks=" + to_string(quotes.prices) +
               " typeCallbacks=" + to_string(quotes.ids.count(58) ? quotes.ids.at(58) : 0) +
               " bid=" + price(bid) + " ask=" + price(ask);
    }
    void checkConfirmation(uint64_t now) {
        if (subscribed && type == 0 && book() && !quotes.unconfirmedLogged &&
            now >= quotes.attemptStart + 3000) {
            quotes.unconfirmedLogged = true;
            stonkerLog.add("Missing feed confirmation " + streamInfo());
        }
    }
    void requestStream(uint64_t now) {
        using namespace wire;
        feed = ++seq;
        quotes.attemptStart = now;
        quotes.firstBook = quotes.unconfirmedLogged = false;
        stonkerLog.add("Subscribe " + symbol + " conId=" + to_string(con) + " req=" + to_string(feed) +
                       " SMART requestedType=3 retry=" + to_string(quotes.retries));
        send(59, i(1, 3));
        halts.watch(feed, con, symbol);
        send(1, i(1, feed) + s(2, stock(symbol, "SMART", con)));
    }
    // Retry only streams with no usable quote or confirmed live/frozen data.
    // Never retry an order. A late tick for a retired stream cannot set prices.
    bool retryStream(uint64_t now) {
        using namespace wire;
        constexpr uint64_t delays[] = {5000, 10000, 20000};
        if (!subscribed || (type != 0 && type != 3) || isfinite(last) || isfinite(bid) ||
            isfinite(ask) || (!feedIssue.empty() && feedIssue.rfind("IB 10167 ", 0) != 0) ||
            quotes.retries >= 3 || now < quotes.attemptStart ||
            now - quotes.attemptStart < delays[quotes.retries])
            return false;
        quotes.attempts +=
            " " + to_string(feed) + "/" + to_string(quotes.messages) + "/" + to_string(quotes.prices);
        halts.forget(*this, feed, true);
        send(2, i(1, feed));
        ++quotes.retries;
        quotes.messages = quotes.prices = quotes.usable = 0;
        quotes.ids.clear();
        quotes.types.clear();
        quotes.fields.clear();
        type = 0;
        clearPrices();
        requestStream(now);
        notice = "Retrying quotes for " + symbol + "  /  " + to_string(quotes.retries) + " of 3";
        return true;
    }
    // Display-only fallback. Keep the original timestamp until a newer bar arrives.
    bool checkHistory(uint64_t now) {
        using namespace wire;
        if (!subscribed || type == 1 || isfinite(last) ||
            (quotes.historyRequests && now - quotes.lastHistory < 60000) || now < quotes.started ||
            now - quotes.started < 4000)
            return false;
        quotes.lastHistory = now;
        ++quotes.historyRequests;
        quotes.barReq = ++seq;
        quotes.historyState = "requested";
        stonkerLog.add("History " + symbol + " req=" + to_string(quotes.barReq));
        send(20, i(1, quotes.barReq) + s(2, stock(symbol, "SMART", con)) + s(4, "1 min") + s(5, "1 D") +
                     s(7, "TRADES") + i(8, 2));
        return true;
    }
    double daily = NAN, realized = NAN, unrealized = NAN;
    map<int, Position> portfolio;
    uint64_t watchAfter = 0;
    map<int, double> pos;
    vector<Row> rows;
    shared_ptr<TradeLog> tradeLog = make_shared<TradeLog>();
    int executionRequest = 0;
    double dayFees = 0;
    bool feesPending = false;
    string feeDay;
    // Rebuild from unique execution IDs on broker updates, never on paint. A fee
    // can arrive before its execution, be revised, or be replayed on reconnect.
    uint64_t feeRevision = 0;
    void refreshFees() {
        ++feeRevision;
        dayFees = 0;
        feesPending = false;
        if (feeDay.empty()) feeDay = today;
        map<string, Row *> permanent;
        map<pair<int,int>, Row *> local;
        for (auto &r : rows) {
            r.fees = r.feeShares = 0;
            if (!r.perm.empty()) permanent[r.perm] = &r;
            if (r.id > 0) local[{r.client, r.id}] = &r;
        }
        for (const auto &item : tradeLog->reports) {
            const auto &f = item.second;
            if (f.identity.empty()) continue;
            bool current = f.day.size() != 8 || feeDay.empty() || f.day == feeDay;
            if (!isfinite(f.amount)) {
                if (current) feesPending = true;
                continue;
            }
            if (current) dayFees += f.amount;
            Row *r = nullptr;
            auto p = permanent.find(f.perm);
            if (p != permanent.end()) r = p->second;
            else if (auto it = local.find({f.client, f.order}); it != local.end() &&
                     (f.perm.empty() || it->second->perm.empty())) r = it->second;
            if (r && r->symbol == f.symbol) {
                r->fees += f.amount;
                r->feeShares += f.shares;
            }
        }
    }
    // Request executions after completedOrderEnd so their target rows already exist.
    // Replay enriches historical rows only, never working orders or automation accounting.
    void restoreExecution(wire::Msg &m) {
        wire::Msg x(m.t(3)), contract(m.t(2));
        if (x.t(4) != account || contract.t(3) != "STK" || contract.t(10) != "USD")
            return;
        string perm = x.ints[9] ? to_string(x.ints[9]) : "";
        int oid = x.ints.count(1) ? x.n(1) : -1;
        auto time = orderTime(x.t(3));
        if (time && today.size() == 8 && to_string(time / 1000000) != today)
            return;
        Row *row = nullptr;
        for (auto &candidate : rows) {
            if (!candidate.restored || !candidate.done || candidate.symbol != contract.t(2) ||
                (candidate.con && contract.n(1) && candidate.con != contract.n(1)))
                continue;
            if (!perm.empty() && !candidate.perm.empty()) {
                if (candidate.perm != perm)
                    continue;
            } else if (oid <= 0 || candidate.id != oid || candidate.client != x.n(10))
                continue;
            if (row)
                return; // Ambiguous identity.
            row = &candidate;
        }
        if (!row)
            return;
        auto &r = *row;
        string side = x.t(6);
        if (side == "BOT") side = "BUY";
        if (side == "SLD") side = "SELL";
        if (!side.empty() && side != r.side)
            return;
        double filled = decimal(x.t(12));
        if (!(filled > 0) || filled < r.filled || (!r.inferredQty && r.qty > 0 && filled > r.qty))
            return;
        if (!perm.empty()) r.perm = perm;
        if (oid > 0) r.executionOrder = oid;
        r.lastExecution = max(r.lastExecution, time);
        double average = x.real(13);
        if (!(average > 0) && decimal(x.t(7)) == filled)
            average = x.real(8);
        if (average > 0 || filled > r.filled)
            r.avg = average > 0 ? average : NAN;
        r.filled = filled;
        if (r.status == "Filled" && r.inferredQty)
            r.qty = filled;
        refreshFees();
        reportOrder(r, "executionHistory");
    }
    void send(int id, string data = "") { transmit(wire::frame(id, data)); }
    void start() { send(71, wire::i(1, client)); }
    bool ready() const { return synced && positions && orders && history && next >= 0; }
    bool paper() const { return synced && !live && account.rfind("DU", 0) == 0; }
    bool allowArm() const { return subscribed && canArmMarket(*this); }
    bool canArmMarket(const Market &m) const {
        return ready() &&
               (paper() || (live && m.type == 1 && expected == account && account.rfind("U", 0) == 0));
    }

    bool canAutomate() const { return (pinned.con || subscribed) && canArmMarket(autoMarket()); }
    bool delayedPaper() const { return type == 3 && paper(); }
    void sync() {
        using namespace wire;
        if (account.empty() || next < 0 || synced)
            return;
        if (account.rfind(live ? "U" : "DU", 0) != 0 || (live && expected.empty()) ||
            (!expected.empty() && expected != account))
            throw runtime_error("Account mismatch. Check mode and account ID.");
        synced = true;
        send(61);
        send(16);
        send(99);
        send(92, i(1, 90000000) + s(2, account));
        notice = "Syncing positions and orders...";
    }
    void marketType(int nextType) {
        setType(nextType);
        if (type != 1) {

            notice = feedIssue.empty()
                         ? symbol + "  /  " + feedLabel() +
                               (paper() ? "  /  Paper orders need a bid and ask." : " data. View only.")
                         : feedIssue;
        } else {
            feedIssue.clear();
            notice =
                "Live feed for " + symbol + (armed ? ". Armed." : ". Review size and arm to trade.");
        }
    }
    void releasePinned() {
        if (!pinned.con)
            return;
        auto it = portfolio.find(pinned.con);
        if (it != portfolio.end() && !it->second.closed && it->second.stockUSD && it->second.feed <= 0) {
            auto &p = it->second;
            static_cast<Market &>(p) = pinned;
            p.qualified = true;
            p.request = 0;
        } else {
            halts.forget(*this, pinned.feed);
            send(2, wire::i(1, pinned.feed));
        }
        pinned = Market{};
    }
    void load(string sym) {
        using namespace wire;
        if (subscribed && automation.active && !pinned.con) {
            pinned = static_cast<const Market &>(*this);
        } else if (subscribed) {
            auto held = portfolio.find(con);
            if (halts.get(con).active() && held != portfolio.end() && !held->second.closed &&
                held->second.stockUSD && held->second.feed <= 0) {
                // Keep monitoring a halted holding while the ticket changes symbols.
                auto &p = held->second;
                static_cast<Market &>(p) = static_cast<const Market &>(*this);
                p.qualified = true;
                p.request = 0;
            } else {
                stonkerLog.add("Unsubscribe " + streamInfo());
                halts.forget(*this, feed);
                send(2, i(1, feed));
            }
        }
        subscribed = false;
        symbol = sym;
        quotes = QuoteReport{};
        con = matches = type = 0;
        tick = 0;
        venues = "";
        nt = {};
        feed = -1;
        clearPrices();
        feedIssue.clear();
        lookup = ++seq;
        stonkerLog.add("Lookup " + symbol + " req=" + to_string(lookup));
        send(9, i(1, lookup) + s(2, stock(symbol, "SMART")));
        notice = "Looking up " + symbol + "...";
    }
    double holdingFor(int key) const {
        return !positions || !key ? NAN : pos.count(key) ? pos.at(key) : 0;
    }
    double holding() const { return holdingFor(con); }
    Ticket plan(int action, string amount, bool dollars, string cents, string route, uint64_t /*now*/,
                int basis = 0, const string &limit = {}, double exitPercent = 0) const {
        return planFor(*this, action, amount, dollars, cents, route, basis, limit, exitPercent);
    }
    Ticket planFor(const Market &m, int action, string amount, bool dollars, string cents, string route,
                   int basis, const string &limit, double exitPercent) const {
        Ticket t;
        auto fail = [&](string msg) {
            t.error = msg;
            return t;
        };
        if (!ready() || (!subscribed && &m != &pinned))
            return fail("Connect and load one US stock first.");
        if (!contains(m.venues, route) || route.find(',') != string::npos)
            return fail(route + " unavailable for " + m.symbol + ". Check Settings and preset route.");
        double h = holdingFor(m.con);
        if (!isfinite(h))
            return fail("Position unknown.");
        for (auto &r : rows)
            if (r.con == m.con || r.symbol == m.symbol) {
                if (!r.done)
                    return fail("Working order on " + m.symbol + ". Cancel or wait for it.");
                if (isfinite(r.base))
                    return fail("Waiting for position update. Reconnect if needed.");
            }
        if (action == 2 && (!h || trunc(h) != h))
            return fail("Exit requires a nonzero whole-share position.");
        bool buy = action == 0 || (action == 2 && h < 0);
        if (buy && h >= 0 && m.nt)
            return fail(m.symbol + " NT / " + m.nt.text);
        t.side = buy ? "BUY" : "SELL";
        t.manual = !limit.empty();
        if (!(t.manual && paper())) {
            if (m.type == 3 && paper()) {
                if (!m.book())
                    return fail("Paper order needs a delayed bid and ask.");
            } else if (paper() && m.type != 1)
                return fail("Paper order needs live or delayed bid and ask. No order queued.");
            else if (!m.liveBook())
                return fail(m.type != 1     ? "Live data required. Order ignored."
                            : m.bid > m.ask ? "Bid exceeds ask. Order ignored."
                                            : "Waiting for both bid and ask. Order ignored.");
        }
        if (t.manual) {
            double raw = decimal(limit);
            auto dot = limit.find('.');
            if (!(raw > 0 && raw < 1e7) || limit.back() == '.' ||
                (dot != string::npos && limit.size() - dot > 5))
                return fail("Enter a positive limit in USD or clear for Auto.");
            double step = max(m.tick, raw >= 1 ? .01 : .0001);
            if (!(step > 0 && abs(raw - round(raw / step) * step) < 1e-8))
                return fail("Limit must match the price increment of " + fmt(step, 4) + ".");
            t.px = raw;
        } else {
            double buffer = decimal(cents);
            if (!(buffer >= 0 && buffer <= 10000))
                return fail("Enter buffer in cents (0 to 10000).");
            double ref = basis == 1   ? (m.bid + m.ask) / 2
                         : basis == 2 ? (buy ? m.bid : m.ask)
                                      : (buy ? m.ask : m.bid);
            double raw = ref + (buy ? buffer : -buffer) / 100;
            if (exitPercent > 0 && !buy)
                raw = ref - ref * (exitPercent / 100);
            double step = max(m.tick, raw >= 1 ? .01 : .0001);
            if (!(raw > 0 && raw < 1e7 && step > 0))
                return fail("Invalid limit price.");
            // Round toward the quote so the buffer is a hard bound.
            t.px = round((buy ? floor(raw / step + 1e-8) : ceil(raw / step - 1e-8)) * step * 1e6) / 1e6;
            if (!(t.px > 0))
                return fail("Limit must be positive.");
        }
        if (action != 2 && !amount.empty() && amount.back() == '.')
            return fail("Finish entering size.");
        double q = action == 2 ? abs(h) : decimal(amount);
        if (action != 2 && dollars)
            q = floor(q / t.px + 1e-9);
        if (!(q >= 1 && q <= 1000000 && trunc(q) == q))
            return fail("Size must yield 1 to 1,000,000 whole shares.");
        if (!buy && q > h)
            return fail("Sell exceeds long position. Short sales disabled.");
        if (buy && h < 0 && q > -h)
            return fail("Cover exceeds short position.");
        t.qty = int(q);
        return t;
    }
    void place(Ticket t, string route) { placeOn(*this, t, route); }
    void placeOn(const Engine &target, Ticket t, string route) {
        if (!armed || managedContract(target.con) || !allowArm() || !target.allowArm() ||
            target.account != account || target.live != live)
            return;
        submitOn(target, t, route, false);
    }
    void placeManaged(Ticket t, string route) { submitOn(autoMarket(), t, route, true); }

  private:
    void submitOn(const Market &target, Ticket t, string route, bool managed) {
        if (managed && (!managedContract(target.con) || target.feed != autoMarket().feed ||
                        !canArmMarket(target) || !target.liveBook()))
            return;
        if (!t.error.empty() || !t.qty || !(t.px > 0 && t.px < 1e7) ||
            (!(paper() && t.manual) &&
             (!target.book() || (target.type != 1 && !(target.type == 3 && paper())))))
            return;
        if (target.nt && t.side == "BUY" && !(holdingFor(target.con) <= -t.qty)) {
            notice = target.symbol + " NT / " + target.nt.text;
            return;
        }
        if (next >= 90000000)
            throw runtime_error("Order ID range exhausted.");
        Row r;
        r.id = next++;
        r.client = client;
        r.symbol = target.symbol;
        r.con = target.con;
        r.side = t.side;
        r.qty = r.left = t.qty;
        r.limit = t.px;
        r.base = holdingFor(target.con);
        r.status = "Sending";
        r.source = managed ? "automation" : "manual";
        r.route = route;
        rows.push_back(r);
        stonkerLog.add("Submit id=" + to_string(r.id) + " " + r.side + " " + shares(r.qty) + " " +
                       r.symbol + " limit=" + logNumber(r.limit) + " route=" + route +
                       " source=" + r.source + " pricing=" + (t.manual ? "manual" : "auto") +
                       " accountMode=" + (live ? "LIVE" : "PAPER") + " feed=" + target.feedLabel());
        actionEvent(r, "submit");
        send(3, wire::limit(client, r.id, account, wire::stock(r.symbol, route, r.con), r.side, t.qty,
                            t.px));
        notice = "Sent " + r.side + " " + to_string(t.qty) + " " + r.symbol + " @ " + price(t.px) +
                 " via " + route;
    }

  public:
    void cancel(Row &r) {
        if (!synced || r.done || r.client != client || r.id < 0)
            return;
        stonkerLog.add("Cancel " + r.symbol + " id=" + to_string(r.id));
        actionEvent(r, "cancel");
        send(4, wire::i(1, r.id) + wire::s(2, ""));
        notice = "Cancel requested. Wait for broker confirmation.";
    }
    void reconcile(Row &r) {
        if (!r.done || !isfinite(r.base))
            return;
        double expectedPos = r.base + (r.side == "BUY" ? 1 : -1) * r.filled;
        if (pos[r.con] == expectedPos)
            r.base = NAN;
    }
    Row *find(int id, int owner, string perm) {
        for (auto it = rows.rbegin(); it != rows.rend(); ++it)
            if ((!perm.empty() && it->perm == perm) ||
                (id >= 0 && it->id == id && it->client == owner && (perm.empty() || it->perm.empty())))
                return &*it;
        return nullptr;
    }
    // Qualify held contracts by ID and pace background subscriptions.
    bool watchPositions(uint64_t now) {
        using namespace wire;
        if (!ready() || now < watchAfter)
            return false;
        for (auto &[id, p] : portfolio) {
            if (p.pnlReq < 0) {
                p.pnlReq = ++seq;
                send(94, i(1, p.pnlReq) + s(2, account) + i(4, id));
                stonkerLog.add("Position P&L " + p.symbol + " req=" + to_string(p.pnlReq));
                watchAfter = now + 300;
                return true;
            }
            if (!p.stockUSD || pos.at(id) == 0 || id == con || managedContract(id) || p.request != -1 ||
                p.feed > 0)
                continue;
            p.request = ++seq;
            send(9, i(1, p.request) + s(2, stock(p.symbol, "SMART", id)));
            watchAfter = now + 300;
            return true;
        }
        return false;
    }
    bool positionMessage(int id, int req, wire::Msg &m, uint64_t now) {
        if (req <= 0)
            return false;
        for (auto &[key, p] : portfolio) {
            if (id == 95 && req == p.pnlReq) {
                double reported = decimal(m.t(2)), dailyValue = m.real(3);
                tradeLog->pnl(key, "ticker=" + p.symbol, dailyValue, m.real(5), m.real(4), now,
                              " shares=" + logNumber(reported));
                // P&L can lead or trail the authoritative position message.
                if (reported == 0 && isfinite(dailyValue))
                    p.finalDay = dailyValue;
                if (reported == pos.at(key) && isfinite(dailyValue)) {
                    p.day = dailyValue;
                    p.pnlShares = reported;
                    p.value = m.real(6);
                }
                return true;
            }
            if (req == p.request) {
                if (id == 10) {
                    wire::Msg c(m.t(2)), details(m.t(3));
                    ++p.matches;
                    if (c.n(1) == key && c.t(2) == p.symbol && c.t(3) == "STK" && c.t(10) == "USD") {
                        p.venues = details.t(4);
                        p.nt = wire::restriction(m.t(3));
                        p.tick = decimal(details.t(2), 0);
                    }
                }
                if (id == 52) {
                    p.request = 0;
                    if (p.matches == 1 && !p.venues.empty() && p.tick > 0) {
                        p.qualified = true;
                        p.feed = ++seq;
                        stonkerLog.add("Portfolio subscribe " + p.symbol + " req=" + to_string(p.feed));
                        send(59, wire::i(1, 3));
                        halts.watch(p.feed, key, p.symbol);
                        send(1, wire::i(1, p.feed) + wire::s(2, wire::stock(p.symbol, "SMART", key)));
                    }
                }
                return true;
            }
            if (req == p.feed) {
                if (id == 58) {
                    p.setType(m.n(2));
                    stonkerLog.add("Portfolio feed " + p.symbol + " req=" + to_string(req) + " " +
                                   p.feedLabel());
                }
                if (id == 1)
                    p.applyTick(m.n(2), m.real(3), now);
                return true;
            }
        }
        return false;
    }
    void receive(int id, const string &data, uint64_t now) {
        using namespace wire;
        if (id == 109 || id == 49) {
            Msg sample(data);
            if (broker.accept(id, sample.ints[1], now))
                stonkerLog.add("Clock sync: " + broker.label(now) + " RTT=" + to_string(broker.rtt) +
                               "ms");
            else
                stonkerLog.add("Clock: ignored invalid, late or inconsistent reply");
            return;
        }
        Msg m(data);
        if (id == 59) {
            tradeLog->fees(m);
            refreshFees();
            return;
        }
        if (id == 11) {
            Msg x(m.t(3)), contract(m.t(2));
            if (!account.empty() && x.t(4) == account && contract.t(3) == "STK" &&
                contract.t(10) == "USD") {
                bool replay = executionRequest && m.n(1) == executionRequest;
                string perm = x.ints[9] ? to_string(x.ints[9]) : "";
                auto row = find(x.n(1), x.n(10), perm);
                auto stamp = orderTime(x.t(3));
                if (!replay && stamp && x.t(3).substr(0, 8) > feeDay)
                    feeDay = x.t(3).substr(0, 8);
                tradeLog->execution(x, contract.t(2),
                                    row && !row->source.empty() ? row->source : "existing", replay);
                refreshFees();
            }
        }
        if (executionRequest && m.n(1) == executionRequest) {
            if (id == 11) {
                restoreExecution(m);
                return;
            }
            if (id == 55) {
                stonkerLog.add("Execution history complete");
                return;
            }
        }
        if (historyReply && historyReply(id, m.n(1), data))
            return;
        if (autoCapture) autoCapture(id, m.n(1), data, m, now);
        if (capture)
            capture(id, m.n(1), data, m, now);
        if (halts.receive(*this, id, m.n(1), m, now))
            return;
        if (observe)
            observe(id, data, now);
        bool was = ready();
        int req = m.n(1);
        if (pinned.con && req == pinned.feed) {
            if (id == 1) {
                pinned.applyTick(m.n(2), m.real(3), now, decimal(m.t(4)));
                return;
            }
            if (id == 2) {
                pinned.applySize(m, now);
                return;
            }
            if (id == 58) {
                pinned.setType(m.n(2));
                return;
            }
        }
        if ((id == 10 || id == 52 || id == 1 || id == 58 || id == 95) &&
            positionMessage(id, req, m, now))
            return;
        if (id == 9) {
            if (req < 0 || req >= 90000000)
                throw runtime_error("Invalid next order ID.");
            next = max(next, req);
            sync();
        }
        if (id == 15) {
            string a = m.t(1);
            while (!a.empty() && a.back() == ',')
                a.pop_back();
            if (a.empty() || a.find(',') != string::npos || (!account.empty() && a != account))
                throw runtime_error("One stable account required.");
            account = a;
            sync();
        }
        if (id == 61 && m.t(1) == account) {
            Msg c(m.t(2));
            int key = c.n(1);
            double qty = decimal(m.t(3));
            pos[key] = qty;
            if (key > 0) {
                auto &p = portfolio[key];
                if (!isfinite(qty)) {
                    if (p.pnlReq > 0)
                        send(95, i(1, p.pnlReq));
                    if (p.feed > 0) {
                        halts.forget(*this, p.feed);
                        send(2, i(1, p.feed));
                    }
                    portfolio.erase(key);
                } else {
                    if (qty == 0) {
                        double px = key == con && subscribed ? last
                                    : managedContract(key)   ? autoMarket().last
                                                             : p.last;
                        if (isfinite(px))
                            p.savedLast = px;
                        if (p.feed > 0) {
                            halts.forget(*this, p.feed);
                            send(2, i(1, p.feed));
                        }
                        static_cast<Market &>(p) = Market{};
                        p.matches = 0;
                        p.request = -1;
                        p.qualified = false;
                        if (isfinite(p.finalDay)) {
                            p.day = p.finalDay;
                            p.pnlShares = 0;
                        }
                    } else if (p.closed) {
                        p.day = p.finalDay = p.pnlShares = p.value = p.savedLast = NAN;
                    }
                    p.closed = qty == 0;
                    p.average = p.closed ? NAN : m.real(4);
                    p.con = key;
                    p.symbol = c.t(2);
                    p.security = c.t(3);
                    p.currency = c.t(10);
                    p.stockUSD = p.security == "STK" && p.currency == "USD" && !p.symbol.empty();
                }
            }
            for (auto &r : rows)
                reconcile(r);
        }
        if (id == 62)
            positions = true;
        if (id == 53)
            orders = true;
        if (id == 102 && !history) {
            history = true;
            if (!rows.empty()) {
                executionRequest = ++seq;
                send(7, i(1, executionRequest) + s(2, s(2, account) + s(5, "STK")));
                stonkerLog.add("Requested execution history for completed orders");
            }
        }
        if (!was && ready()) {
            stonkerLog.add(string("Sync complete ") + (paper() ? "PAPER" : "LIVE"));
            notice = "Connected. Enter a symbol and press Enter.";
        }
        if (id == 94 && req == 90000000) {
            daily = m.real(2);
            unrealized = m.real(3);
            realized = m.real(4);
            tradeLog->pnl(0, "account", daily, realized, unrealized, now);
        }
        if (id == 10 && req > 0 && req == lookup) {
            Msg c(m.t(2)), details(m.t(3));
            ++matches;
            if (c.t(2) == symbol && c.t(3) == "STK" && c.t(10) == "USD") {
                con = c.n(1);
                venues = details.t(4);
                nt = wire::restriction(m.t(3));
                tick = decimal(details.t(2), 0);
            }
        }
        if (id == 52 && req > 0 && req == lookup) {
            stonkerLog.add("Contract " + symbol + " req=" + to_string(req) +
                           " matches=" + to_string(matches) + " conId=" + to_string(con) +
                           " tick=" + fmt(tick, 6) + " venues=" + venues);
            lookup = -1;
            if (matches != 1 || con <= 0) {
                con = 0;
                nt = {};
                notice = "No unique US stock. Check ticker.";
                return;
            }
            if (auto it = portfolio.find(con); it != portfolio.end()) {
                auto &p = it->second;
                if (p.feed > 0) {
                    halts.forget(*this, p.feed, true);
                    send(2, i(1, p.feed));
                }
                static_cast<Market &>(p) = Market{};
                p.symbol = symbol;
                p.con = con;
                p.request = -1;
                p.matches = 0;
                p.qualified = false;
            }
            subscribed = true;
            quotes.started = now;
            quotes.initialFarm = marketFarmSeen;
            if (nt) stonkerLog.add(symbol + " NT / " + nt.text);
            if (pinned.con == con) {
                pinned.nt = nt;
                static_cast<Market &>(*this) = std::move(pinned);
                pinned = Market{};
                quotes.attemptStart = now;
                notice = "Sharing automation feed for " + symbol;
                return;
            }
            requestStream(now);
            notice = "Waiting for quotes on " + symbol;
        }
        if (subscribed && id == 1 && req != feed)
            ++quotes.ignoredTicks;
        if (subscribed && req == feed) {
            ++quotes.messages;
            ++quotes.ids[id];
            if (id == 58)
                ++quotes.types[m.n(2)];
        }
        if (subscribed && quotes.barReq > 0 && req == quotes.barReq) {
            if (id == 17) {
                // HistoricalData bars arrive oldest first. Msg retains the last repeated field.
                Msg bar(m.t(2));
                double stamp = decimal(bar.t(1)), close = bar.real(5);
                if (stamp > 0 && stamp >= quotes.stamp && stamp < 4102444800.0 && close > 0) {
                    quotes.stamp = static_cast<long long>(stamp);
                    quotes.barClose = close;
                    quotes.historyState = "received";
                }
            }
            if (id == 108 && quotes.historyState == "requested")
                quotes.historyState = "empty";
        }
        if (id == 58 && subscribed && req == feed) {
            auto before = feedLabel();
            marketType(m.n(2));
            stonkerLog.add("Type callback " + before + " -> " + streamInfo() +
                           " elapsedMs=" + to_string(now - quotes.attemptStart));
        }
        if (id == 2 && subscribed && req > 0 && req == feed)
            applySize(m, now);
        if (id == 1 && subscribed && req == feed) {
            int field = m.n(2);
            ++quotes.prices;
            quotes.fields[field] = m.real(3);
            if (m.real(3) > 0)
                ++quotes.usable;
            int old = type;
            applyTick(field, m.real(3), now, decimal(m.t(4)));
            if (type != old) {
                marketType(type);
                stonkerLog.add("Type from tick " + to_string(field) + " " + streamInfo());
            }
            if (book() && !quotes.firstBook) {
                quotes.firstBook = true;
                stonkerLog.add("First book " + streamInfo() +
                               " elapsedMs=" + to_string(now - quotes.attemptStart));
            }
        }
        if (id == 4) {
            int code = m.n(3);
            if ((code == 201 || code == 202 || (req >= 0 && find(req, client, ""))) && !m.t(4).empty())
                stonkerLog.add("OrderMessage id=" + to_string(req) + " code=" + to_string(code) +
                               " text=" + brokerText(m.t(4), account));
            if ((code != 2104 || !marketFarmSeen) && (code != 2106 || !historyFarmSeen))
                stonkerLog.add("IB code=" + to_string(code) + " req=" + to_string(req) +
                               (req == feed && subscribed ? " " + symbol : ""));
            if (req > 0 && (code == 354 || code == 10089 || code == 10168 || code == 10186 ||
                            code == 10197 || code == 300 || code == 101)) {
                if (req == pinned.feed) {
                    pinned.clearPrices();
                    pinned.type = 0;
                }
                if (req == feed) {
                    stonkerLog.add("Reset feed on IB " + to_string(code) + " " + streamInfo());
                    quotes.firstBook = false;
                    quotes.unconfirmedLogged = false;
                    clearPrices();
                    type = 0;
                }
                for (auto &[id, p] : portfolio)
                    if (p.feed == req) {
                        p.clearPrices();
                        p.type = 0;
                    }
            }
            if (code == 2104)
                marketFarmSeen = true;
            if (code == 2106)
                historyFarmSeen = true;
            if (subscribed && (req == feed || req == quotes.barReq || req <= 0)) {
                ++quotes.errors[code];
                if (code == 2188 && req == quotes.barReq && req > 0)
                    return;
                if (req > 0 && req == quotes.barReq)
                    quotes.historyState = "IB " + to_string(code);
            }
            if (code == 300 && req >= 100000000 && req < feed)
                return;
            if (code == 326)
                throw runtime_error(
                    "IB 326  /  API client ID 37 already in use. Close the other client.");
            if (code == 1100 || code == 1101 || code == 1102 || code == 1300 || code == 2110 ||
                code == 2103)
                throw runtime_error("IB " + to_string(code) + "  /  " + brokerText(m.t(4), account));
            if (code == 2104 || code == 2106 || code == 2158 || code == 2107 || code == 2108)
                return;
            notice = "IB " + to_string(code) + "  " + m.t(4);
            if (subscribed && req == feed &&
                (code == 354 || code == 10089 || code == 10090 || code == 10167 || code == 10168 ||
                 code == 10186 || code == 10197))
                feedIssue = notice;
            if (auto r = find(req, client, ""); r && !r->done) {
                if (code == 201) {
                    r->done = true;
                    r->status = "Rejected";
                    reconcile(*r);
                }
                if (code == 202)
                    r->status = "Cancel notice";
                if (code == 201 || code == 202)
                    reportOrder(*r, "error");
                else
                    actionEvent(*r, "IB-" + to_string(code));
            }
        }
        if (id == 5 || id == 101) {
            bool done = id == 101;
            int k = done ? 1 : 2;
            Msg c(m.t(k)), o(m.t(k + 1)), state(m.t(k + 2));
            if (o.t(12) != account || c.t(3) != "STK" || c.t(10) != "USD")
                return;
            auto stamp = state.t(29);
            if (done && stamp.size() >= 8 && !today.empty() && stamp.substr(0, 8) != today &&
                stamp.find_first_not_of("0123456789") >= 8)
                return;
            int oid = done ? (o.ints.count(2) ? o.n(2) : -1) : req, owner = o.n(1);
            string perm = o.ints[3] ? to_string(o.ints[3]) : "";
            Row *r = find(oid, owner, perm);
            if (!r) {
                rows.emplace_back();
                r = &rows.back();
            }
            if (!done && r->done)
                return;
            if (oid >= 0)
                r->id = oid;
            if (oid >= 90000000)
                throw runtime_error("Unexpected order ID range.");
            if (oid >= next && next >= 0)
                next = oid + 1;
            r->client = owner;
            if (!perm.empty())
                r->perm = perm;
            r->symbol = c.t(2);
            r->con = c.n(1);
            r->side = o.t(5);
            r->route = c.t(8);
            if (!state.t(26).empty() && r->rejection != state.t(26)) {
                r->rejection = state.t(26);
                stonkerLog.add("OrderReject " + r->symbol + " id=" + to_string(oid) +
                               " text=" + brokerText(r->rejection, account));
            }
            r->status = state.t(1);
            if (r->status.empty())
                r->status = state.t(30);
            if (done && !history && !isfinite(r->base))
                r->restored = true;
            r->limit = o.real(9);
            r->qty = decimal(o.t(6), r->qty);
            if (!(r->qty > 0) && done)
                r->qty = decimal(state.t(32), r->qty);
            r->filled = max(r->filled, decimal(o.t(115), 0));
            if (done && r->status == "Filled" && !(r->qty > 0)) {
                r->inferredQty = true;
                if (r->filled > 0)
                    r->qty = r->filled;
            }
            if (r->status == "Filled" && r->qty > 0)
                r->filled = max(r->filled, r->qty);
            r->done =
                done || r->status == "Filled" || r->status == "Cancelled" || r->status == "ApiCancelled";
            r->left = r->done ? 0 : r->qty - r->filled;
            if (state.real(31) > 0)
                r->avg = state.real(31);
            automationFill(*r, r->filled, state.real(31));
            if (!stamp.empty()) {
                r->stamp = stamp;
                r->completedAt = orderTime(stamp);
            }
            if (r->status != "PreSubmitted")
                r->held.clear();
            if (!tradeLog->reports.empty()) refreshFees();
            reportOrder(*r, done ? "completedOrder" : "openOrder");
            reconcile(*r);
        }
        // A fast fill can arrive before openOrder or orderStatus. Only reconcile
        // known orders. A fill by itself does not describe the original order size.
        if (id == 11) {
            Msg x(m.t(3));
            if (x.t(4) != account)
                return;
            string perm = x.ints[9] ? to_string(x.ints[9]) : "";
            Row *r = find(x.n(1), x.n(10), perm);
            if (!r)
                return;
            double filled = decimal(x.t(12));
            if (!isfinite(filled) || filled < r->filled)
                return;
            if (!perm.empty())
                r->perm = perm;
            if (filled != r->filled)
                stonkerLog.add("Fill " + r->symbol + " id=" + to_string(r->id) +
                               " cumulative=" + shares(filled));
            r->filled = filled;
            r->avg = x.real(13, r->avg);
            automationFill(*r, filled, x.real(13));
            if (r->filled == r->qty) {
                r->done = true;
                r->status = "Filled";
            }
            r->left = r->done ? 0 : r->qty - r->filled;
            if (r->done)
                r->held.clear();
            reportOrder(*r, "execution");
            reconcile(*r);
        }
        if (id == 3) {
            int owner = m.n(9);
            string perm = m.ints[6] ? to_string(m.ints[6]) : "";
            Row *r = find(req, owner, perm);
            if (!r)
                return;
            string status = m.t(2);
            if (r->done && status != "Filled")
                return;
            if (!perm.empty())
                r->perm = perm;
            if (status == "Filled" && decimal(m.t(3), -1) < r->qty)
                return;
            r->held = m.t(10);
            r->status = status;
            r->filled = max(r->filled, decimal(m.t(3), 0));
            r->left = decimal(m.t(4));
            automationFill(*r, decimal(m.t(3)), m.real(5));
            if (decimal(m.t(3), 0) >= r->filled && m.real(5) > 0)
                r->avg = m.real(5);
            r->done = status == "Filled" || status == "Cancelled" || status == "ApiCancelled";
            if (r->done)
                r->left = 0;
            reportOrder(*r, "orderStatus");
            reconcile(*r);
        }
    }
};
