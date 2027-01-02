#pragma once
#include "automation/strategy.hpp"
#include "automation/pullback_trial.hpp"
#include <iomanip>
#include <sstream>
namespace autom {
// A pending reservation survives a crash. Recovery never infers a fill or resends.
struct Ledger {
    string path;
    Stamp day = 0;
    double lost = 0;
    bool pending = false;
    bool read(const string &file, Stamp session) {
        path = file;
        day = session;
        lost = 0;
        pending = false;
        error_code ec;
        if (path.empty())
            return true;
        if (!filesystem::exists(path, ec))
            return !ec;
        ifstream f(path);
        Stamp saved;
        if (!(f >> saved >> lost >> pending) || !isfinite(lost) || lost < 0)
            return false;
        if (saved != day && !pending)
            lost = 0;
        return true;
    }
    bool save(bool outstanding, double amount) {
        if (!path.empty()) {
            string tmp = path + ".tmp";
            ofstream f(tmp);
            f << day << " " << setprecision(17) << amount << " " << outstanding << "\n";
            f.close();
            error_code ec;
            if (!f)
                return false;
            filesystem::rename(tmp, path, ec);
            if (ec)
                return false;
        }
        pending = outstanding;
        lost = amount;
        return true;
    }
};
struct Controller {
    Engine &e;
    const Market &market() const { return e.autoMarket(); }
    Display &d;
    explicit Controller(Engine &engine) : e(engine), d(e.automation) {}
    PullbackTrial *trial = nullptr; // Owned by an isolated scanner slot.
    Strategy s;
    Ledger ledger;
    string directory, route;

    int hist = 0, fine = 0, ticks = 0, order = -1, qty = 0, initial = 0, attempts = 0;
    bool a = false, b = false, warm = false, cancelling = false, closing = false, trimmed = false,
         failed = false, manual = false;
    uint64_t armed = 0, sent = 0, first = 0, lastTrade = 0, warning = 0, ended = 0;
    uint64_t cooldownUntil = 0;
    // During continuous monitoring armed is the time the last position became flat.
    void setCooldown(double net) {
        int seconds = net < -1e-8 ? int(s.cfg.v[kcooldownLoss])
                    : net > 1e-8 ? int(s.cfg.v[kcooldownWin]) : 0;
        cooldownUntil = seconds ? armed + 1000ULL * seconds : 0;
    }
    bool cooling(uint64_t now) const { return now < cooldownUntil; }
    void showCooldown(uint64_t now) {
        d.watch = string("Cooldown after ") + (s.lastTradeLost ? "loss" : "profit") +
                  " / " + to_string((cooldownUntil - now + 999) / 1000) + "s remaining";
    }
    Stamp session = 0, barTime = 0, resumeBar = 0;
    double initialStop = 0, avg = 0, stop = 0, target = 0, peak = 0, risk = 0, loss = 0, prior = 0,
           reserved = 0;
    string trouble, warningText, exitReason, stopKind;
    function<void(const string &, const string &)> trace;
    void audit(const string &message) const {
        if (trace) trace("audit", message);
        if (!trial) stonkerLog.add("Automation " + market().symbol + " " + message);
    }
    string activation() const {
        string line = "activation version=" + appVersion + " execution=";
        line += d.shadow ? "Shadow" : e.live ? "Live" : "Paper";
        line += " stopAfterTrade=" + to_string(d.stopAfterTrade);
        line += " route=" + route + " tick=" + fmt(market().tick, 6) +
                " candleSeconds=" + to_string(s.cfg.seconds()) + " dailyLossUsed=" + fmt(ledger.lost, 6);
        for (int i = 0; i < tabs[4]; ++i) {
            const auto &f = fields[i];
            string value = fmt(s.cfg.v[i], 8);
            while (value.back() == '0') value.pop_back();
            if (value.back() == '.') value.pop_back();
            if (Config::allowance(i)) value += s.cfg.percent[i] ? "%" : "c";
            if (*f.choices) {
                istringstream choices(f.choices);
                string item;
                for (int j = 0; j <= int(s.cfg.v[i]); ++j)
                    getline(choices, item, '|');
                value += "[" + item + "]";
            }
            line += " " + string(f.name) + "=" + value;
        }
        return line;
    }
    void entryLog(const Plan &p, bool forced) const {
        auto &v = s.cfg.v;
        string limits;
        auto add = [&](string name) { limits += (limits.empty() ? "" : "+") + name; };
        if (p.qty == v[kshares]) add("shares");
        if (p.qty == p.byValue) add("value");
        if (!v[ksize] && p.qty == p.byRisk) {
            if (p.budget == v[krisk]) add("riskBudget");
            if (p.budget == v[kloss] - ledger.lost) add("dailyRemaining");
        }
        audit(string("entry source=") + (forced ? "BuyNow" : "breakout") +
              " trigger=" + fmt(p.trigger, 6) + " buyLimit=" + fmt(p.limit, 6) +
              " pullbackLow=" + fmt(p.low, 6) + " initialStop=" + fmt(p.stop, 6) +
              " bid=" + fmt(market().bid, 6) + " ask=" + fmt(market().ask, 6) +
              " riskBudget=" + fmt(v[krisk], 6) + " dailyRemaining=" + fmt(v[kloss] - ledger.lost, 6) +
              " effectiveBudget=" + fmt(p.budget, 6) + " exitAllowance=" + fmt(p.exitAllowance, 8) +
              " roundTripFees=" + fmt(2 * s.cfg.fee(p.qty), 8) +
              " riskPerShare=" + fmt(p.perShare, 8) + " byRisk=" + fmt(p.byRisk, 0) + " byValue=" +
              fmt(p.byValue, 0) + " byShares=" + fmt(v[kshares], 0) + " chosen=" + to_string(p.qty) +
              " chopFilter=" + (s.filterChop() ? "on" : "off") +
              " limitedBy=" + limits + " plannedRisk=" + fmt(p.qty * p.perShare, 8));
    }
    void closeFor(const string &why) {
        if (!closing) {
            exitReason = why;
            audit("exitTriggered reason=" + why + " stop=" + fmt(stop, 6) +
                  " bid=" + fmt(market().bid, 6));
        }
        closing = true;
    }
    void logSale(int count, double limit) const {
        audit("exit reason=" + (closing ? exitReason : "first-target") + " shares=" + to_string(count) +
              " bid=" + fmt(market().bid, 6) + " stop=" + fmt(stop, 6) + " target=" + fmt(target, 6) +
              (d.shadow ? " simulatedFill=" : " sellLimit=") + fmt(limit, 6));
    }
    map<Stamp, Bar> coarse, small;
    vector<Bar> buffer;
    vector<int> orders;
    Plan candidate;
    // A Scanner signal is consumed synchronously, before simulated fill handling.
    function<void(const Controller &)> accepted;
    bool signalsOnly=false;
    string boundAccount;
    bool boundLive=false;
    bool signal = false, waitingPrint = false;
    function<time_t()> logTime = [] { return time(nullptr); };
    string lastReason;
    void log(string x, const string &detail = {}) {
        if (x.empty())
            return;
        d.status = detail.empty() ? x : x + "   " + detail;
        if (lastReason == x)
            return;
        lastReason = x;
        if (trace) trace("decision", d.status);
        d.haltAlert = false;
        if (!trial) stonkerLog.add("Automation " + market().symbol + " " + d.status);
        time_t now = logTime();
        tm t{};
#ifdef _WIN32
        localtime_s(&t, &now);
#else
        localtime_r(&now, &t);
#endif
        char stamp[16];
        strftime(stamp, sizeof stamp, "%H:%M:%S ", &t);
        d.log.append(stamp + market().symbol + "  " + d.status);
    }
    void alarm(string reason) {
        d.alarm = true;
        log(reason);
    }
    void end(string reason) {
        if (d.exposed && d.stats().qty)
            d.stats().finish(false);
        d.pendingBuy = false;
        d.active = false;
        d.exposed = false;
        d.watch.clear();
        d.feed.clear();
        d.plan.clear();
        manual = false;
        log(reason);
        if (ticks && e.ready())
            e.releaseLast(ticks);
        ticks = 0;
        e.releasePinned();
    }
    bool clean() const {
        for (auto &r : e.rows)
            if ((r.con == market().con || r.symbol == market().symbol) && (!r.done || isfinite(r.base)))
                return false;
        return e.holdingFor(market().con) == 0;
    }
    void start(Config cfg, string venue, uint64_t now, Stamp utc, const Controller *scanner=nullptr) {
        if (d.active)
            return;
        boundAccount = scanner ? e.account : "";
        boundLive = e.live;
        auto sessions = std::move(d.sessions);
        auto historyLog = std::move(d.log);
        d = Display{};
        d.log = std::move(historyLog);
        d.sessions = std::move(sessions);
        d.mode = !cfg.v[kmode] ? 0 : e.live ? 2 : 1;
        lastReason.clear();
        d.shadow = !cfg.v[kmode];
        d.stopAfterTrade = cfg.stopAfterTrade;
        if (market().nt) {
            alarm("NT / " + market().nt.text);
            return;
        }
        if (!cfg.valid() || !e.canAutomate() || !market().liveBook() || !market().con || !clean() ||
            !contains(market().venues, venue) || venue.find(',') != string::npos) {
            alarm("Need live book, flat position, valid route and no pending orders");
            return;
        }
        if (e.halts.get(market().con).active()) {
            alarm("Trading halted - monitoring unavailable");
            d.haltAlert = true;
            return;
        }
        session = opening(utc);
        if (utc < session || utc >= session + 16 * 3600) {
            alarm("Outside 04:00-20:00 ET");
            return;
        }
        if (!e.canLast(market().con, now)) {
            alarm("Tick pacing - retry after 16 seconds");
            return;
        }
        if (!d.shadow) {
            if (e.account.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != string::npos ||
                !ledger.read(directory.empty() ? "" : directory + "stonker-" + e.account + ".risk",
                             session)) {
                alarm("Risk file unavailable");
                return;
            }
            if (ledger.pending) {
                alarm("Unresolved trade - verify in TWS, then acknowledge");
                return;
            }
        } else if (ledger.day != session || !ledger.path.empty())
            ledger = {"", session};
        lastClosed = -1;
        if (d.shadow || feeAccount != e.account || feeSession != session ||
            feeSource.lock() != e.tradeLog) {
            settlements.clear();
            feeAccount = e.account;
            feeSession = session;
            feeSource = e.tradeLog;
            seenFees = e.feeRevision;
        }
        if (ledger.lost >= cfg.v[kloss]) {
            alarm("Daily loss cap reached");
            return;
        }
        sim = {};
        s = Strategy{};
        s.seed(session, cfg);
        route = venue;
        armed = now;
        cooldownUntil = 0;
        exiting = a = b = warm = closing = trimmed = cancelling = failed = manual = signal = false;
        waitingPrint = false;
        first = lastTrade = warning = ended = barTime = resumeBar = 0;
        order = -1;
        qty = initial = attempts = 0;
        avg = stop = target = peak = risk = loss = prior = reserved = 0;
        trouble.clear();
        warningText.clear();
        orders.clear();
        coarse.clear();
        small.clear();
        buffer.clear();
        candidate = {};
        exitReason.clear();
        stopKind = "initial";
        d.activeConfig = cfg;
        d.active = true;
        audit(activation());
        log(string(d.shadow ? "Shadow" : e.live ? "Live" : "Paper") + " - loading candles and trades");
        using namespace wire;

        auto contract = wire::s(2, stock(market().symbol, "SMART", market().con));
        ticks = e.acquireLast(market().con, market().symbol, now);
        if (scanner) {
            s = scanner->s;
            s.cfg = cfg;
            warm = true;
            hist = fine = -1;
            lastTrade = scanner->lastTrade;
            prior = scanner->prior;
            barTime = scanner->barTime;
            resumeBar = scanner->resumeBar;
            candidate = scanner->candidate;
            signal = true;
            return;
        }
        hist = ++e.seq;
        fine = ++e.seq;

        auto history = [&](int req, string size, string span) {
            e.send(20, i(1, req) + contract + wire::s(4, size) + wire::s(5, span) + i(6, 0) +
                           wire::s(7, "TRADES") + i(8, 2));
        };
        history(hist, "1 min", "2 D");
        history(fine, "5 secs", "3600 S");
    }
    // Use the normal account ledger, order IDs and exit manager. A separate L1
    // subscription keeps exits working after Scanner releases the recorder.
    bool follow(const Controller &from, const string &venue, uint64_t now, Stamp utc) {
        const auto &m=from.market();
        if (d.active || e.pinned.con || !from.d.shadow || !from.warm || !m.con ||
            !from.candidate.reason.empty() || !from.candidate.qty || m.nt ||
            !contains(m.venues,venue) || venue.empty() || !e.canArmMarket(m) ||
            !from.fresh(now) || from.session!=opening(utc)) return false;
        if (!e.subscribed || e.con!=m.con) {
            e.pinned=m;
            e.pinned.feed=++e.seq;
            e.halts.watch(e.pinned.feed,m.con,m.symbol);
            e.send(1,wire::i(1,e.pinned.feed)+wire::s(2,wire::stock(m.symbol,"SMART",m.con)));
        }
        auto cfg=from.s.cfg;
        cfg.v[kmode]=1;
        cfg.stopAfterTrade=true;
        start(cfg,venue,now,utc,&from);
        if (!d.active) { e.releasePinned(); return false; }
        if (candidate.qty*candidate.perShare+ledger.lost > cfg.v[kloss]+1e-7) {
            end("Scanner skipped - insufficient remaining daily risk");
            return false;
        }
        step(now,utc);
        if (d.active && !d.exposed) end("Scanner signal expired");
        return d.active;
    }
    bool fresh(uint64_t now) const {
        return market().liveBook() && now - market().bt <= s.cfg.v[kage] &&
               now - market().at <= s.cfg.v[kage];
    }
    void observe(int id, const string &data, uint64_t now, Stamp utc) {
        if (!d.active)
            return;
        vector<string> bars;
        wire::Msg m(data, id == 17 ? &bars : nullptr);
        int req = m.n(1);
        if (id == 4) {
            int code = m.n(3);
            if (code == 2104 || code == 2106 || code == 2158 || code == 2107 || code == 2108 ||
                code == 2188)
                return;
            if (req == hist || req == fine || req == ticks || req == market().feed ||
                (order >= 0 && req == order) || req <= 0) {
                warningText = "IB " + to_string(code) + " " + brokerText(m.t(4), e.account);
                if (order >= 0 && req == order &&
                    (code == 10147 || code == 10148 || code == 135 || code == 103 || code == 201))
                    d.alarm = true;
                warning = now;
                log(warningText);
                if (req == ticks || req == market().feed || req == hist || req == fine || req <= 0)
                    trouble = warningText;
            }
        }

        if (id == 1 && req == market().feed && m.n(2) == 1)
            observeBid(m.real(3));
        if ((req == hist || req == fine) && !warm) {
            if (id == 17)
                for (auto &raw : bars) {
                    wire::Msg x(raw);
                    double t = decimal(x.t(1)), o = x.real(2), h = x.real(3), l = x.real(4),
                           c = x.real(5), v = decimal(x.t(6)), wap = decimal(x.t(7));
                    if (!(t > 0 && t <= utc && l > 0 && l <= min(o, c) && max(o, c) <= h && v >= 0 &&
                          isfinite(o) && isfinite(c) && isfinite(h)))
                        continue;
                    (req == hist ? coarse
                                 : small)[Stamp(t)] = {Stamp(t), o, h, l, c, v, v * (wap > 0 ? wap : c)};
                }
            if (id == 108)
                (req == hist ? a : b) = true;
            if (a && b) {
                if (coarse.empty() || small.empty()) {
                    trouble = "Missing historical candles";
                    return;
                }
                Stamp cut = (small.begin()->first + 59) / 60 * 60;
                for (auto &[t, x] : coarse)
                    if (t < cut)
                        s.add(x);
                for (auto &[t, x] : small)
                    if (t >= cut)
                        s.add(x);
                Stamp boundary = small.rbegin()->first + 5;
                for (auto &x : buffer)
                    if (x.t >= boundary)
                        s.add(x);
                buffer.clear();
                warm = true;
                prior = s.high;
                log("History ready - waiting for fresh trade");
            }
        }
        if (id != 99 || req != ticks || m.n(2) != 1)
            return;
        observeLast(LastPrint::decode(m),now,utc);
    }
    void observeBid(double price) {
        if (d.active && price > 0 && stop > 0 && price <= stop && market().type == 1 && d.exposed)
            closeFor(stopKind + "-stop-bid");
    }
    void observeLast(const LastPrint &print, uint64_t now, Stamp utc) {
        if (!d.active) return;
        Stamp t = print.time;
        double px = print.price, v = print.size;
        if (e.halts.get(market().con).active())
            return;
        if (print.excluded || !(px > 0 && v > 0) || t > utc + 1 || t < utc - 2 || t < session ||
            t >= session + 57600 || t < s.latest)
            return;
        Bar tick{t, px, px, px, px, v, v * px};
        if (!warm) {
            if (buffer.size() < 100000)
                buffer.push_back(tick);
            else
                trouble = "History backlog";
            return;
        }
        if (trial && d.shadow) trial->print(now, px, v, market(), print.serial);
        lastTrade = now;
        if (t - t % s.entry.period != barTime) {
            signal = waitingPrint = false;
            barTime = t - t % s.entry.period;
            prior = s.high;
        }
        bool awaiting = waitingPrint;
        waitingPrint = false;
        double old = s.entry.bars.empty() ? 0 : s.entry.bars.back().c;
        s.add(tick);
        if (d.exposed) {
            if (px <= stop)
                closeFor(stopKind + "-stop-trade");
            return;
        }
        if (d.pendingBuy)
            return;
        if (t < resumeBar) {
            signal = false;
            candidate.reason = "Waiting for next candle";
            return;
        }
        candidate =
            s.evaluate(market().bid, market().ask, market().tick, s.cfg.v[kloss] - ledger.lost, prior);
        if (candidate.trigger && px + 1e-8 >= candidate.trigger) {
            bool confirmed = signal;
            signal = (confirmed || awaiting || old < candidate.trigger - 1e-8) && candidate.reason.empty() &&
                     fresh(now) && !e.halts.get(market().con).active();
            if (cooling(now))
                signal = false;
            if (signal && trial && d.shadow && !trial->accepts()) {
                signal = false;
                candidate.reason = "Buying volume or pressure below threshold";
                audit("filter skip buyShares=" + fmt(trial->flow->shares, 0) +
                      " buyUSD=" + fmt(trial->flow->bought, 2) + " totalUSD=" + fmt(trial->flow->dollars, 2));
            }
            // A small print keeps a valid crossing eligible until this candle ends.
            // Once confirmed, a smaller print in the same dispatch must not undo it.
            if (signal && !confirmed && v < s.cfg.v[kminPrint]) {
                waitingPrint = true;
                signal = false;
                candidate.reason = "Waiting for minimum print";
                candidate.detail = fmt(v, 0) + " / " + fmt(s.cfg.v[kminPrint], 0) + " shares";
            } else if (!signal) {
                s.missed = barTime;
                if (candidate.reason.empty())
                    candidate.reason = "Break already passed or stale book";
            }
        } else
            signal = false;
    }
    void submit(bool buy, int count, double px, uint64_t now) {
        if (d.shadow)
            return;
        if (!boundAccount.empty() && (e.account!=boundAccount || e.live!=boundLive)) {
            failed=true;
            alarm("Connection changed - check orders in TWS");
            return;
        }
        order = e.next;
        sent = now;
        cancelling = false;
        ended = 0;
        e.placeManaged(Ticket{buy ? "BUY" : "SELL", "", count, px}, route);
        if (e.next == order) {
            order = -1;
            failed = true;
            alarm("Order blocked - check TWS");
            return;
        }
        if (orders.empty())
            d.firstOrder = order;
        orders.push_back(order);
        log(string(e.live ? "LIVE " : "PAPER ") + (buy ? "BUY sent " : "SELL sent ") + to_string(count) + " @ " + price(px));
    }
    void cancel(uint64_t now) {
        if (order < 0 || cancelling)
            return;
        auto r = e.find(order, Engine::client, "");
        if (r && !r->done) {
            cancelling = true;
            sent = now;
            e.cancel(*r);
            log("Waiting for cancel confirmation");
        }
    }
    void disarm(uint64_t now, bool exit = false) {
        if (!d.active)
            return;
        if (!d.exposed) {
            end(d.pendingBuy ? "SIM BUY canceled - monitoring stopped" : "Monitoring stopped");
            return;
        }
        d.stopAfterTrade = true;
        if (exit)
            closeFor("exit-all");
        auto r = e.find(order, Engine::client, "");
        if (r && (exit || r->side == "BUY"))
            cancel(now);
        log(exit ? "Exit requested" : "Entries off - still managing position");
    }
    // One estimate per filled order, including partial cancellations and exit retries.
    // The broker may split an order into many executions with separate fee reports.
    struct FeeOrder {
        int id, shares;
        double estimate;
    };
    struct Settlement {
        int group;
        double grossLoss, fees = 0;
        vector<FeeOrder> legs;
        double debit() const { return max(0., grossLoss + fees); }
    };
    vector<Settlement> settlements;
    uint64_t seenFees = 0;
    std::weak_ptr<TradeLog> feeSource;
    Stamp feeSession = 0;
    string feeAccount;
    int lastClosed = -1;

    double orderFees(const Settlement &trade, bool &pending) {
        double total = 0;
        pending = false;
        for (auto &leg : trade.legs) {
            auto row = e.find(leg.id, Engine::client, "");
            if (row && row->tradeGroup == trade.group && row->source == "automation" &&
                abs(row->feeShares - leg.shares) < 1e-7 && isfinite(row->fees))
                total += row->fees;
            else {
                pending = true;
                total += leg.estimate;
            }
        }
        return total;
    }

    // Called after complete network batches, even while the monitor is stopped.
    // Recompute deltas from cumulative reports so duplicates and revisions are safe.
    void reconcileFees() {
        if (settlements.empty() || seenFees == e.feeRevision || feeAccount != e.account ||
            feeSource.lock() != e.tradeLog)
            return;
        for (auto &trade : settlements) {
            bool pending;
            double fees = orderFees(trade, pending);
            if (abs(fees - trade.fees) < 1e-9)
                continue;
            double debit = max(0., trade.grossLoss + fees);
            double delta = debit - trade.debit();
            if (abs(delta) > 1e-9 && !ledger.save(ledger.pending, max(0., ledger.lost + delta))) {
                trouble = "Fee correction could not be saved - check risk ledger";
                alarm(trouble);
                return;
            }
            trade.fees = fees;
            bool latest = trade.group == lastClosed;
            if (latest) {
                s.lastTradeLost = debit > 1e-8;
                if (d.active && !d.exposed)
                    setCooldown(-trade.grossLoss - fees);
            }
            // An unsubmitted setup may now fail chop or have a different risk budget.
            if (!d.exposed && (latest || abs(delta) > 1e-9)) {
                signal = manual = false;
                candidate = {};
                d.plan.clear();
            }
            audit("feeCorrection firstOrder=" + to_string(trade.group) +
                  " feesUSD=" + fmt(fees, 8) + " netUSD=" + fmt(-trade.grossLoss - fees, 8) +
                  " dailyLossUsed=" + fmt(ledger.lost - reserved, 8) +
                  (pending ? " estimated=1" : " estimated=0") +
                  (latest ? string(" chopFilter=") + (s.filterChop() ? "on" : "off") : ""));
        }
        seenFees = e.feeRevision;
        if (d.active && !d.exposed && ledger.lost >= s.cfg.v[kloss])
            end("Daily loss cap reached after fees");
    }

    void complete(uint64_t now, Stamp utc) {
        double costs = d.stats().tradeFees;
        bool pending = false;
        if (!d.shadow) {
            Settlement trade{d.firstOrder, loss, 0, {}};
            for (int id : orders) {
                auto row = e.find(id, Engine::client, "");
                if (row && row->filled > 0) {
                    int shares = int(row->filled);
                    trade.legs.push_back({id, shares, s.cfg.fee(shares)});
                }
            }
            costs = trade.fees = orderFees(trade, pending);
            if (!ledger.save(false, max(0., ledger.lost - reserved) + trade.debit())) {
                d.alarm = true;
                end("Risk file error - reconcile in TWS");
                return;
            }
            if (initial) {
                lastClosed = trade.group;
                settlements.push_back(std::move(trade));
            }
        } else
            ledger.lost += max(0., loss + costs);
        if (initial) {
            auto &stats = d.stats();
            bool missing = stats.qty || (!d.shadow && any_of(orders.begin(), orders.end(), [&](int oid) {
                    auto row = e.find(oid, Engine::client, "");
                    return !row || row->counted != row->filled;
                }));
            stats.incomplete |= missing;
            audit("closed grossUSD=" + fmt(stats.trade, 8) + " entryCost=" + fmt(stats.tradeCost, 8) +
                  " feesUSD=" + fmt(costs, 8) + " netUSD=" + fmt(stats.trade - costs, 8) +
                  (pending ? " estimated=1" : " estimated=0") +
                  " grossReturn=" + (missing ? "--" : returnText(stats.tradeReturn(0))) +
                  " sessionReturn=" + (stats.incomplete ? "--" : returnText(stats.sessionReturn(0))));
            stats.finish(!missing);
        }
        d.position = d.shadow ? "Simulation flat" : "Flat";
        if (!initial) {
            end("Entry closed without fill - check decision log");
            return;
        }
        string result = "Closed / gross " + money(-loss);
        result += (pending ? " / est. fees $" : " / fees $") + fmt(costs) + " / net " + money(-loss - costs);
        if (d.stopAfterTrade || failed || !trouble.empty() || d.alarm || d.stats().incomplete ||
            !clean() || e.halts.get(market().con).active() || utc < session ||
            utc >= session + 57600 - 15 || ledger.lost >= s.cfg.v[kloss]) {
            end(result + (ledger.lost >= s.cfg.v[kloss] ? " / daily loss cap reached" : " / stopped"));
            return;
        }
        s.lastTradeLost = loss + costs > 1e-8;
        if (s.cfg.v[kchopMode] == 1) {
            result += s.lastTradeLost ? " / chop filter on" : " / chop filter off";
            audit(string("chopFilter=") + (s.lastTradeLost ? "on" : "off") +
                  (pending ? " basis=estimated-net" : " basis=net"));
        }
        // Keep the subscription, indicators, session history and loss ledger.
        // Never allow the closing candle to trigger a second entry.
        d.exposed = false;
        d.firstOrder = -1;
        d.watch.clear();
        d.feed.clear();
        d.plan.clear();
        armed = now;
        setCooldown(-loss - costs);
        first = lastTrade = sent = ended = warning = 0;
        initial = qty = attempts = 0;
        order = -1;
        orders.clear();
        avg = initialStop = stop = target = peak = risk = loss = reserved = 0;
        closing = exiting = cancelling = trimmed = manual = signal = failed = false;
        exitReason.clear();
        stopKind = "initial";
        warningText.clear();
        candidate = {};
        resumeBar = utc - utc % s.entry.period + s.entry.period;
        if (cooling(now)) {
            showCooldown(now);
            log(result + " / cooldown " + to_string((cooldownUntil - now) / 1000) + "s");
        } else
            log(result + " / watching for next setup");
    }
    void position(int count, double fill, uint64_t now, bool estimated = false) {
        bool changed = count != initial || avg != fill;
        qty = count;
        initial = count;
        avg = fill;
        risk = avg - initialStop + s.cfg.costsPerShare(count, count);
        target = avg + s.cfg.costsPerShare(count, s.cfg.trimShares(count)) + risk * s.cfg.v[ktarget];
        if (changed)
            audit("position shares=" + to_string(count) +
                  (estimated ? " provisionalAvg=" : " avgFill=") + fmt(avg, 8) +
                  " initialStop=" + fmt(initialStop, 6) + " target=" + fmt(target, 8));
        if (!first) {
            first = now;
            peak = avg;
        }
        if (avg <= initialStop)
            closeFor("fill-at-or-below-stop");
    }
    // Use cumulative totals, including late executions, and wait for the independent position callback.
    bool reconcile(uint64_t now, Stamp utc) {
        if (d.shadow)
            return true;
        int buys = 0, sells = 0;
        double cost = 0, proceeds = 0;
        bool estimated = false;
        Row *active = nullptr;
        for (int oid : orders) {
            auto r = e.find(oid, Engine::client, "");
            if (!r || r->con != market().con || r->side != (oid == orders.front() ? "BUY" : "SELL") ||
                !isfinite(r->qty) || !isfinite(r->filled) || r->filled < 0 || r->filled > r->qty ||
                trunc(r->filled) != r->filled) {
                alarm("Unexpected order - check TWS");
                return false;
            }
            if (oid == order)
                active = r;
            if (!r->filled)
                continue;
            double fill = r->avg > 0 ? r->avg : r->limit;
            if (r->side == "BUY") {
                estimated = !(r->avg > 0) || r->counted != r->filled;
                buys += int(r->filled);
                cost += fill * r->filled;
            } else {
                sells += int(r->filled);
                proceeds += fill * r->filled;
            }
        }
        if (buys) {
            position(buys, cost / buys, now, estimated);
            qty -= sells;
            loss = avg * sells - proceeds;
        }
        if (active && !active->done && active->side == "BUY" && buys > 0 && market().liveBook() &&
            market().bid >= target)
            cancel(now);
        if (active && !active->done && active->side == "BUY" && lastTrade &&
            now - lastTrade > s.cfg.v[kage])
            cancel(now);
        if (active && !active->done) {
            if ((closing && active->side == "BUY") || now - sent >= s.cfg.v[kwait] ||
                active->status == "Inactive" || (!trouble.empty() && active->side == "BUY")) {
                if (cancelling) {
                    if (now - sent >= s.cfg.v[kwait])
                        alarm("Cancel unresolved - check TWS now");
                } else
                    cancel(now);
            }
            return false;
        }
        if (active && active->status == "Rejected" && active->side == "SELL") {
            failed = true;
            alarm("Exit rejected - take over in TWS");
        }
        if (failed)
            return false;
        if (!ended)
            ended = now;
        // Allow a late execution to overtake a cancelled status before replacing.
        if (active && (active->status == "Cancelled" || active->status == "ApiCancelled") &&
            now - ended < 300)
            return false;
        if (qty < 0 || qty != e.holdingFor(market().con) || !cleanOrders()) {
            // A completed sell may arrive one network batch ahead of the
            // portfolio update. Stay exposed and block entries until both agree.
            bool awaitingFlat = !qty && active && active->side == "SELL" && active->status == "Filled" &&
                                e.holdingFor(market().con) > 0;
            if ((closing && !awaitingFlat) || now - ended > 2000)
                alarm("Position mismatch - check TWS now");
            return false;
        }
        order = -1;
        if (!qty) {
            complete(now, utc);
            return false;
        }
        return true;
    }
    bool cleanOrders() const {
        for (auto &r : e.rows)
            if ((r.con == market().con || r.symbol == market().symbol) && (!r.done || isfinite(r.base)))
                return false;
        return true;
    }
    // A simulated buy takes one snapshot. Never add a late fill to an open position.
    struct Simulation {
        Plan buy;
        bool forced = false, selling = false, closing = false;
        int usedShares = 0;
        uint64_t due = 0, usedRevision = 0;
        double sellLimit = 0;
    } sim;
    void simulateBuy(uint64_t now, Stamp utc) {
        if (now < sim.due)
            return;
        auto &m = market();
        auto &p = sim.buy;
        auto &v = s.cfg.v;
        d.pendingBuy = signal = manual = false;
        d.feed.clear();
        d.plan.clear();
        audit("shadowBuyCheck bid=" + fmt(m.bid, 6) + " ask=" + fmt(m.ask, 6) +
              " displayed=" + to_string(m.askShares) + " requested=" + to_string(p.qty));
        string reject;
        if (!fresh(now) || now - lastTrade > v[kage] || utc - s.latest > 2)
            reject = "stale data";
        else if (m.bid <= p.stop)
            reject = "stop reached";
        else if (!sim.forced && m.ask + 1e-8 < p.trigger)
            reject = "ask below trigger";
        else if (m.ask > p.limit + 1e-8)
            reject = "ask above limit";
        else if (!s.cfg.spreadAllowed(m.bid, m.ask))
            reject = "spread widened";
        else if (!m.askShares)
            reject = "no displayed ask size";
        if (!reject.empty()) {
            resumeBar = utc - utc % s.entry.period + s.entry.period;
            candidate = {};
            log("SIM BUY missed - " + reject);
            return;
        }
        int count = min(p.qty, m.askShares);
        double px = min(p.limit, m.ask + v[kshadowSlip] / 100.);
        d.exposed = true;
        d.watch.clear();
        initialStop = stop = p.stop;
        position(count, px, now);
        d.stats().fill(true, count, px, m.symbol, localStamp(logTime()), s.cfg.fee(count));
        d.position = "Simulated long   " + to_string(count) + " shares @ " + price(px);
        log("SIM BUY " + to_string(count) + "/" + to_string(p.qty) + " @ " + price(px) +
            (count < p.qty ? " - partial, rest canceled" : ""));
    }
    // Each partial sale is a separate simulated limit order. A stop supersedes a pending trim.
    void simulateSale(int count, uint64_t now, Stamp utc) {
        auto &m = market();
        auto &v = s.cfg.v;
        if (!sim.selling) {
            double raw = m.bid - s.cfg.offset(kslip, m.bid);
            double step = max(m.tick, raw >= 1 ? .01 : .0001);
            sim.sellLimit = max(step, ceil(raw / step - 1e-8) * step);
            sim.selling = true;
            sim.closing = closing;
            sim.due = now + uint64_t(v[kshadowDelay]);
            log("SIM SELL pending " + to_string(count) + " @ limit " + price(sim.sellLimit));
        }
        if (now < sim.due)
            return;
        if (m.bid + 1e-8 < sim.sellLimit) {
            sim.selling = false;
            log("SIM SELL missed - bid below limit, rechecking");
            return;
        }
        if (sim.usedRevision != m.bidRevision) {
            sim.usedShares = 0;
            sim.usedRevision = m.bidRevision;
        }
        int available = m.bidShares - sim.usedShares;
        if (available <= 0) {
            log("SIM SELL waiting for new displayed bid size");
            return;
        }
        sim.selling = false;
        int filled = min(count, available);
        sim.usedShares += filled;
        double px = max(sim.sellLimit, m.bid - v[kshadowSlip] / 100.);
        audit("shadowSellCheck limit=" + fmt(sim.sellLimit, 6) + " displayed=" +
              to_string(m.bidShares) + " available=" + to_string(available) + " requested=" + to_string(count));
        logSale(filled, px);
        d.stats().fill(false, filled, px, m.symbol, localStamp(logTime()), s.cfg.fee(filled));
        loss += (avg - px) * filled;
        qty -= filled;
        log("SIM SELL " + to_string(filled) + "/" + to_string(count) + " @ " + price(px) +
            " / " + to_string(qty) + " left");
        d.position = qty ? "Simulated long   " + to_string(qty) + " shares" : "Simulation flat";
        if (!qty)
            complete(now, utc);
    }
    void step(uint64_t now, Stamp utc, bool permitted = true) {
        reconcileFees();
        if (!d.active)
            return;
        auto &v = s.cfg.v;
        bool halt = e.halts.get(market().con).active();
        if (warm) {
            d.metrics = "HOD " + price(s.high) + "    VWAP " + price(s.vw()) + "    EMA9 " +
                        price(s.ema) + "    MACD " + fmt(s.macd, 4) + "    Hist " +
                        fmt(s.macd - s.signal, 4);
            d.filters = "Spread " + fmt(100 * (market().ask - market().bid) / market().bid) +
                        "%    Pullback " + to_string(candidate.count) + " bars    Retracement " +
                        fmt(candidate.depth, 1) + "%    Loss used $" + fmt(ledger.lost - reserved);
        }
        if (!d.exposed) {
            if (market().nt) {
                end("NT / " + market().nt.text);
                return;
            }
            if (!permitted || !clean() || !e.canAutomate() || !market().liveBook() || !trouble.empty() ||
                utc < session || utc >= session + 57600 - 15 || halt) {
                end(halt              ? "Trading halted - monitoring stopped"
                    : trouble.empty() ? "Monitoring stopped - check feed, session or position"
                                      : trouble);
                d.alarm = true;
                d.haltAlert = halt;
                return;
            }
            if (!warm && now - armed > 20000) {
                end("Stopped - candle history did not load in 20s");
                return;
            }
            if (v[ktimeout] > 0 && now - armed >= v[ktimeout] * 1000) {
                end("No entry in " + to_string(int(v[ktimeout])) + "s - watch timer expired");
                return;
            }
            d.watch = "Watching / ";
            d.watch += v[ktimeout] > 0
                           ? to_string(int(v[ktimeout]) - int((now - armed) / 1000)) + "s left"
                           : "watch timer off";
            d.watch += d.shadow ? " / simulated trades only" : " / no order sent";
            if (d.pendingBuy) {
                simulateBuy(now, utc);
                return;
            }
            if (cooling(now)) {
                signal = manual = false;
                d.plan.clear();
                d.feed.clear();
                showCooldown(now);
                return;
            }
            if (cooldownUntil) {
                cooldownUntil = 0;
                log("Cooldown ended - watching for a fresh setup");
            }
            if (!warm || !lastTrade) {
                if (warm && now - armed > 10000)
                    log("No fresh Last trades - check tick permissions and IBKR clock");
                return;
            }
            if (!fresh(now) || now - lastTrade > v[kage] || utc - s.latest > 2 || utc < s.latest - 1) {
                signal = manual = false;
                d.plan.clear();
                string missing;
                if (now - market().bt > v[kage])
                    missing += " bid";
                if (now - market().at > v[kage])
                    missing += " ask";
                if (now - lastTrade > v[kage] || utc - s.latest > 2 || utc < s.latest - 1)
                    missing += " trade";
                d.feed = "Entry paused - waiting for fresh" + missing;
                return;
            }
            d.feed.clear();
            if (s.latest < resumeBar) {
                manual = signal = false;
                log("Waiting for next candle");
                return;
            }
            bool forced = manual;
            if (manual) {
                manual = false;
                candidate = s.evaluate(market().bid, market().ask, market().tick, v[kloss] - ledger.lost,
                                       prior, true);
                signal = candidate.reason.empty();
            }
            auto &p = candidate;
            d.plan = p.trigger
                         ? "Preview   Trigger " + price(p.trigger) + "   Limit " + price(p.limit) +
                               "   Stop " + price(p.stop) +
                               (p.qty ? "   " + to_string(p.qty) + " sh   Risk $" +
                                            fmt(p.qty * p.perShare) : "")
                         : "";
            if (!signal) {
                log(p.reason, p.detail);
                return;
            }
            signal = false;
            if (!s.cfg.spreadAllowed(market().bid, market().ask)) {
                candidate.reason = "Spread too wide";
                candidate.detail = spreadDetail(s.cfg, market().bid, market().ask);
                log(candidate.reason, candidate.detail);
                return;
            }
            if (market().ask > p.limit + 1e-8 || market().bid <= p.stop || !p.qty) {
                log("Break skipped - book moved");
                return;
            }
            if (trial && d.shadow)
                audit("filter pass buyShares=" + fmt(trial->flow->shares, 0) +
                      " buyUSD=" + fmt(trial->flow->bought, 2) + " totalUSD=" + fmt(trial->flow->dollars, 2));
            if (d.shadow && accepted && !forced) accepted(*this);
            if (signalsOnly) return; // No simulated fill, position, cooldown or P&L.
            entryLog(p, forced);
            if (d.shadow && v[kshadowBook]) {
                sim.buy = p;
                sim.forced = forced;
                sim.due = now + uint64_t(v[kshadowDelay]);
                d.pendingBuy = true;
                d.watch.clear();
                d.plan = "SIM BUY pending   " + to_string(p.qty) + " shares   Limit " + price(p.limit);
                log(d.plan);
                simulateBuy(now, utc);
                return;
            }
            initialStop = stop = p.stop;
            auto beforeWrite = chrono::steady_clock::now();
            if (!d.shadow) {
                reserved = p.qty * p.perShare;
                if (!ledger.save(true, ledger.lost + reserved)) {
                    end("Cannot reserve risk - entry blocked");
                    d.alarm = true;
                    return;
                }
            }
            if (!d.shadow && chrono::steady_clock::now() - beforeWrite > chrono::milliseconds(100)) {
                if (!ledger.save(false, ledger.lost - reserved))
                    d.alarm = true;
                end("Risk write delayed - entry skipped");
                return;
            }
            d.exposed = true;
            d.plan.clear();
            d.watch.clear();
            if (d.shadow) {
                position(p.qty, market().ask, now);
                d.stats().fill(true, p.qty, market().ask, market().symbol, localStamp(logTime()), s.cfg.fee(p.qty));
                d.position = "Simulated long   " + to_string(qty) + " shares @ " + price(avg);
                log("SIM BUY " + to_string(qty) + " @ " + price(avg));
            } else
                submit(true, p.qty, p.limit, now);
            return;
        }
        if (utc >= session + 57600 - 15 && utc < session + 57600)
            closeFor("session-close");
        if (utc >= session + 57600 || utc < session) {
            if (order >= 0)
                cancel(now);
            alarm("Session ended - verify position in TWS");
            return;
        }
        if (order >= 0 && (!fresh(now) || halt || !trouble.empty())) {
            auto current = e.find(order, Engine::client, "");
            if (current && current->side == "BUY")
                cancel(now);
        }
        if (market().liveBook() && now - market().bt <= v[kage] && market().bid <= stop)
            closeFor(stopKind + "-stop-bid");
        if (first &&
            ((v[kmaxTime] && now - first >= 1000 * v[kmaxTime]) ||
             (v[kstall] && now - first >= 1000 * v[kstall] && peak < avg + s.cfg.costsPerShare(initial, qty) + risk * v[kprogress])))
            closeFor(v[kmaxTime] && now - first >= 1000 * v[kmaxTime] ? "max-hold" : "no-progress");
        if (!trouble.empty()) {
            alarm(trouble);
        }
        if (closing && order >= 0 && !exiting)
            cancel(now);
        bool settled = reconcile(now, utc);
        if (!d.active || !d.exposed)
            return;
        d.position = string(d.shadow ? "SIM   " : "") + to_string(qty) + " shares    Avg " + price(avg) +
                     "    Stop " + price(stop) + "    Target " + price(target) + "    " +
                     fmt(risk > 0 ? (market().bid - avg - s.cfg.costsPerShare(initial, qty)) / risk : NAN) + " R";
        if (!settled)
            return;
        if (!market().liveBook() || now - market().bt > v[kage] || halt) {
            alarm(halt ? "Local stop suspended - trading halted. Check TWS"
                       : "Local stop suspended - stale book. Check TWS");
            d.haltAlert = halt;
            return;
        }
        if (d.status.find("Local stop suspended") == 0) {
            d.alarm = false;
            log("Live bid restored");
        }
        peak = max(peak, market().bid);
        if (trial && d.shadow && !closing && trial->failed(now, first, market().bid, avg, peak, risk))
            closeFor("failed-breakout");
        if (v[kcross] && s.prev >= 0 && s.macd < s.signal)
            closeFor("macd-cross");
        int trim = s.cfg.trimShares(initial);
        trimmed = initial - qty >= trim;
        double previous = stop;
        if (trimmed) {
            double breakeven = avg + s.cfg.costsPerShare(initial, qty);
            if (breakeven > avg) {
                double step = max(market().tick, breakeven >= 1 ? .01 : .0001);
                breakeven = ceil(breakeven / step - 1e-8) * step;
            }
            if (v[kbe] && breakeven > stop) {
                stop = breakeven;
                stopKind = "breakeven";
            }
            auto &bars = s.trailing.period == s.entry.period ? s.entry.bars : s.trailing.bars;
            if (v[ktrail] && bars.size() > 1 && bars[bars.size() - 2].l > stop) {
                stop = bars[bars.size() - 2].l;
                stopKind = "trailing";
            }
        }
        // Independent of the target sale. Use the same fee basis as the displayed R multiple.
        if (!closing && v[kfloorStart] > 0 && risk > 0) {
            double base = avg + s.cfg.costsPerShare(initial, qty);
            if (peak + 1e-10 >= base + risk * v[kfloorStart]) {
                double level = max(base, peak - risk * v[kfloorGap]);
                double step = max(market().tick, avg >= 1 ? .01 : .0001);
                double raised = ceil(level / step - 1e-8) * step;
                if (raised > stop) {
                    stop = raised;
                    stopKind = "profit-floor";
                }
            }
        }
        if (previous != stop)
            audit("stopChanged reason=" + stopKind + " stop=" + fmt(stop, 6));
        if (market().bid <= stop)
            closeFor(stopKind + "-stop-bid");
        if (sim.selling && closing != sim.closing)
            sim.selling = false;
        if (!closing && !sim.selling && (trimmed || market().bid < target)) {
            if (!d.alarm && (!warning || now - warning > 3000))
                log(trimmed ? "Managing remainder" : "Local stop active");
            return;
        }
        if (closing && !exiting)
            attempts = 0;
        if (attempts >= 4) {
            alarm("Exit retries exhausted - take over in TWS");
            return;
        }
        int count = closing ? qty : min(qty, trim - initial + qty);
        if (d.shadow && v[kshadowBook]) {
            simulateSale(count, now, utc);
            return;
        }
        if (d.shadow) {
            logSale(count, market().bid);
            d.stats().fill(false, count, market().bid, market().symbol, localStamp(logTime()), s.cfg.fee(count));
            loss += (avg - market().bid) * count;
            qty -= count;
            log("SIM SELL " + to_string(count) + " @ " + price(market().bid) + " / " + to_string(qty) +
                " left");
            d.position = qty ? "Simulated long   " + to_string(qty) + " shares" : "Simulation flat";
            if (!qty)
                complete(now, utc);
            return;
        }
        bool pct = s.cfg.percent[kslip];
        auto ticket = e.planFor(market(), 1, to_string(count), false, pct ? "0" : fmt(v[kslip], 4),
                                route, 0, {}, pct ? v[kslip] : 0);
        if (!ticket.error.empty()) {
            alarm(ticket.error);
            return;
        }
        logSale(count, ticket.px);
        exiting = closing;
        ++attempts;
        submit(false, count, ticket.px, now);
    }
    bool exiting = false;
};
} // namespace autom
