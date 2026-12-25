#pragma once
#include "automation/strategy.hpp"
#include <iomanip>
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
    Display &d;
    explicit Controller(Engine &engine) : e(engine), d(e.automation) {}
    Strategy s;
    Ledger ledger;
    string directory, route;

    int hist = 0, fine = 0, ticks = 0, order = -1, qty = 0, initial = 0, attempts = 0;
    bool a = false, b = false, warm = false, cancelling = false, closing = false, trimmed = false,
         failed = false, manual = false;
    uint64_t armed = 0, sent = 0, first = 0, lastTrade = 0, warning = 0, ended = 0;
    Stamp session = 0, barTime = 0;
    double initialStop = 0, avg = 0, stop = 0, target = 0, peak = 0, risk = 0, loss = 0, prior = 0,
           reserved = 0;
    string trouble, warningText;
    map<Stamp, Bar> coarse, small;
    vector<Bar> buffer;
    vector<int> orders;
    Plan candidate;
    bool signal = false;
    function<time_t()> logTime = [] { return time(nullptr); };
    string lastReason;
    void log(string x, const string &detail = {}) {
        if (x.empty())
            return;
        d.status = detail.empty() ? x : x + "   " + detail;
        if (lastReason == x)
            return;
        lastReason = x;
        d.haltAlert = false;
        stonkerLog.add("Automation " + e.symbol + " " + d.status);
        time_t now = logTime();
        tm t{};
#ifdef _WIN32
        localtime_s(&t, &now);
#else
        localtime_r(&now, &t);
#endif
        char stamp[16];
        strftime(stamp, sizeof stamp, "%H:%M:%S ", &t);
        d.log.append(stamp + e.symbol + "  " + d.status);
    }
    void alarm(string reason) {
        d.alarm = true;
        log(reason);
    }
    void end(string reason) {
        if (d.exposed && d.stats().qty)
            d.stats().finish(false);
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
    }
    bool clean() const {
        for (auto &r : e.rows)
            if ((r.con == e.con || r.symbol == e.symbol) && (!r.done || isfinite(r.base)))
                return false;
        return e.holding() == 0;
    }
    void start(Config cfg, string venue, uint64_t now, Stamp utc) {
        if (d.active)
            return;
        auto sessions = std::move(d.sessions);
        auto historyLog = std::move(d.log);
        d = Display{};
        d.log = std::move(historyLog);
        d.sessions = std::move(sessions);
        d.mode = !cfg.v[kmode] ? 0 : e.live ? 2 : 1;
        lastReason.clear();
        d.shadow = !cfg.v[kmode];
        if (!cfg.valid() || !e.allowArm() || !e.liveBook() || !e.con || !clean() ||
            !contains(e.venues, venue) || venue.find(',') != string::npos) {
            alarm("Need live book, flat position, valid route and no pending orders");
            return;
        }
        if (e.halts.get(e.con).active()) {
            alarm("Trading halted - monitoring unavailable");
            d.haltAlert = true;
            return;
        }
        session = opening(utc);
        if (utc < session || utc >= session + 16 * 3600) {
            alarm("Outside 04:00-20:00 ET");
            return;
        }
        if (!e.canLast(e.con, now)) {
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
        if (ledger.lost >= cfg.v[kloss]) {
            alarm("Daily loss cap reached");
            return;
        }
        s = Strategy{};
        s.seed(session, cfg);
        route = venue;
        armed = now;
        exiting = a = b = warm = closing = trimmed = cancelling = failed = manual = signal = false;
        first = lastTrade = warning = ended = barTime = 0;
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
        d.active = true;
        log(string(d.shadow ? "Shadow" : e.live ? "Live" : "Paper") + " - loading candles and trades");
        using namespace wire;

        auto contract = wire::s(2, stock(e.symbol, "SMART", e.con));
        ticks = e.acquireLast(e.con, e.symbol, now);
        hist = ++e.seq;
        fine = ++e.seq;

        auto history = [&](int req, string size, string span) {
            e.send(20, i(1, req) + contract + wire::s(4, size) + wire::s(5, span) + i(6, 0) +
                           wire::s(7, "TRADES") + i(8, 2));
        };
        history(hist, "1 min", "2 D");
        history(fine, "5 secs", "3600 S");
    }
    bool fresh(uint64_t now) const {
        return e.liveBook() && now - e.bt <= s.cfg.v[kage] && now - e.at <= s.cfg.v[kage];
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
            if (req == hist || req == fine || req == ticks || req == e.feed ||
                (order >= 0 && req == order) || req <= 0) {
                warningText = "IB " + to_string(code) + " " + m.t(4);
                if (order >= 0 && req == order &&
                    (code == 10147 || code == 10148 || code == 135 || code == 103 || code == 201))
                    d.alarm = true;
                warning = now;
                log(warningText);
                if (req == ticks || req == e.feed || req == hist || req == fine || req <= 0)
                    trouble = warningText;
            }
        }

        if (id == 1 && req == e.feed && m.n(2) == 1 && m.real(3) > 0 && stop > 0 && m.real(3) <= stop &&
            e.type == 1 && d.exposed)
            closing = true;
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
        wire::Msg x(m.t(3)), attr(x.t(2));
        Stamp t = x.ints[1];
        double px = x.real(3), v = decimal(x.t(4));
        if (e.halts.get(e.con).active())
            return;
        if (attr.n(1) || attr.n(2) || !(px > 0 && v > 0) || t > utc + 1 || t < utc - 2 || t < session ||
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
        lastTrade = now;
        if (t - t % s.entry.period != barTime) {
            signal = false;
            barTime = t - t % s.entry.period;
            prior = s.high;
        }
        double old = s.entry.bars.empty() ? 0 : s.entry.bars.back().c;
        s.add(tick);
        if (d.exposed) {
            if (px <= stop)
                closing = true;
            return;
        }
        candidate = s.evaluate(e.bid, e.ask, e.tick, s.cfg.v[kloss] - ledger.lost, prior);
        if (candidate.trigger && px + 1e-8 >= candidate.trigger) {
            signal = (signal || old < candidate.trigger - 1e-8) && candidate.reason.empty() &&
                     fresh(now) && !e.halts.get(e.con).active();
            if (!signal) {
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
        order = e.next;
        sent = now;
        cancelling = false;
        ended = 0;
        e.placeOn(e, Ticket{buy ? "BUY" : "SELL", "", count, px}, route, true);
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
            end("Monitoring stopped");
            return;
        }
        if (exit)
            closing = true;
        auto r = e.find(order, Engine::client, "");
        if (r && (exit || r->side == "BUY"))
            cancel(now);
        log(exit ? "Exit requested" : "Entries off - still managing position");
    }
    void complete() {
        if (!d.shadow && !ledger.save(false, ledger.lost - reserved + max(0., loss))) {
            alarm("Risk file error - reconcile in TWS");
            d.active = false;
            return;
        }
        if (d.shadow)
            ledger.lost += max(0., loss);
        if (initial) {
            auto &stats = d.stats();
            bool missing = stats.qty || (!d.shadow && any_of(orders.begin(), orders.end(), [&](int oid) {
                    auto row = e.find(oid, Engine::client, "");
                    return !row || row->counted != row->filled;
                }));
            stats.incomplete |= missing;
            stats.finish(!missing);
        }
        d.position = d.shadow ? "Simulation flat" : "Flat";
        end(!initial ? "Entry closed without fill - check decision log"
                     : "Finished / gross P&L $" + fmt(-loss));
    }
    void position(int count, double fill, uint64_t now) {
        qty = count;
        initial = count;
        avg = fill;
        risk = avg - initialStop;
        target = avg + risk * s.cfg.v[ktarget];
        if (!first) {
            first = now;
            peak = avg;
        }
        if (risk <= 0)
            closing = true;
    }
    // Use cumulative totals, including late executions, and wait for the independent position callback.
    bool reconcile(uint64_t now) {
        if (d.shadow)
            return true;
        int buys = 0, sells = 0;
        double cost = 0, proceeds = 0;
        Row *active = nullptr;
        for (int oid : orders) {
            auto r = e.find(oid, Engine::client, "");
            if (!r || r->con != e.con || r->side != (oid == orders.front() ? "BUY" : "SELL") ||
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
                buys += int(r->filled);
                cost += fill * r->filled;
            } else {
                sells += int(r->filled);
                proceeds += fill * r->filled;
            }
        }
        if (buys) {
            position(buys, cost / buys, now);
            qty -= sells;
            loss = avg * sells - proceeds;
        }
        if (active && !active->done && active->side == "BUY" && buys > 0 && e.liveBook() &&
            e.bid >= target)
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
        if (qty < 0 || qty != e.holding() || !cleanOrders()) {
            if (closing || now - ended > 2000)
                alarm("Position mismatch - check TWS now");
            return false;
        }
        order = -1;
        if (!qty) {
            complete();
            return false;
        }
        return true;
    }
    bool cleanOrders() const {
        for (auto &r : e.rows)
            if ((r.con == e.con || r.symbol == e.symbol) && (!r.done || isfinite(r.base)))
                return false;
        return true;
    }
    void step(uint64_t now, Stamp utc, bool permitted = true) {
        if (!d.active)
            return;
        auto &v = s.cfg.v;
        bool halt = e.halts.get(e.con).active();
        if (warm) {
            d.metrics = "HOD " + price(s.high) + "    VWAP " + price(s.vw()) + "    EMA9 " +
                        price(s.ema) + "    MACD " + fmt(s.macd, 4) + "    Hist " +
                        fmt(s.macd - s.signal, 4);
            d.filters = "Spread " + fmt(100 * (e.ask - e.bid) / e.bid) + "%    Pullback " +
                        to_string(candidate.count) + " bars    Retracement " + fmt(candidate.depth, 1) +
                        "%    Loss used $" + fmt(ledger.lost - reserved);
        }
        if (!d.exposed) {
            if (!permitted || !clean() || !e.allowArm() || !e.liveBook() || !trouble.empty() ||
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
            if (!warm || !lastTrade) {
                if (warm && now - armed > 10000)
                    log("No fresh Last trades - check tick permissions and IBKR clock");
                return;
            }
            if (!fresh(now) || now - lastTrade > v[kage] || utc - s.latest > 2 || utc < s.latest - 1) {
                signal = manual = false;
                d.plan.clear();
                string missing;
                if (now - e.bt > v[kage]) missing += " bid";
                if (now - e.at > v[kage]) missing += " ask";
                if (now - lastTrade > v[kage] || utc - s.latest > 2 || utc < s.latest - 1)
                    missing += " trade";
                d.feed = "Entry paused - waiting for fresh" + missing;
                return;
            }
            d.feed.clear();
            if (manual) {
                manual = false;
                candidate = s.evaluate(e.bid, e.ask, e.tick, v[kloss] - ledger.lost, prior, true);
                signal = candidate.reason.empty();
            }
            auto &p = candidate;
            d.plan = p.trigger
                         ? "Preview   Trigger " + price(p.trigger) + "   Limit " + price(p.limit) +
                               "   Stop " + price(p.stop) +
                               (p.qty ? "   " + to_string(p.qty) + " sh   Risk $" +
                                            fmt(p.qty * (p.limit - p.stop + v[kslip] / 100)) : "")
                         : "";
            if (!signal) {
                log(p.reason, p.detail);
                return;
            }
            signal = false;
            if (e.ask > p.limit + 1e-8 || e.bid <= p.stop ||
                100 * (e.ask - e.bid) / e.bid > v[kspread] || !p.qty) {
                log("Break skipped - book moved");
                return;
            }
            initialStop = stop = p.stop;
            auto beforeWrite = chrono::steady_clock::now();
            if (!d.shadow) {
                reserved = p.qty * (p.limit - stop + v[kslip] / 100);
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
                position(p.qty, e.ask, now);
                d.stats().fill(true, p.qty, e.ask, e.symbol, localStamp(logTime()));
                d.position = "Simulated long   " + to_string(qty) + " shares @ " + price(avg);
                log("SIM BUY " + to_string(qty) + " @ " + price(avg));
            } else
                submit(true, p.qty, p.limit, now);
            return;
        }
        if (utc >= session + 57600 - 15 && utc < session + 57600)
            closing = true;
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
        if (e.liveBook() && now - e.bt <= v[kage] && e.bid <= stop)
            closing = true;
        if (first &&
            ((v[kmaxTime] && now - first >= 1000 * v[kmaxTime]) ||
             (v[kstall] && now - first >= 1000 * v[kstall] && peak < avg + risk * v[kprogress])))
            closing = true;
        if (!trouble.empty()) {
            alarm(trouble);
        }
        if (closing && order >= 0 && !exiting)
            cancel(now);
        bool settled = reconcile(now);
        if (!d.active)
            return;
        d.position = string(d.shadow ? "SIM   " : "") + to_string(qty) + " shares    Avg " + price(avg) + "    Stop " + price(stop) +
                     "    Target " + price(target) + "    " +
                     fmt(risk > 0 ? (e.bid - avg) / risk : NAN) + " R";
        if (!settled)
            return;
        if (!e.liveBook() || now - e.bt > v[kage] || halt) {
            alarm(halt ? "Local stop suspended - trading halted. Check TWS"
                       : "Local stop suspended - stale book. Check TWS");
            d.haltAlert = halt;
            return;
        }
        if (d.status.find("Local stop suspended") == 0) {
            d.alarm = false;
            log("Live bid restored");
        }
        peak = max(peak, e.bid);
        if (v[kcross] && s.prev >= 0 && s.macd < s.signal)
            closing = true;
        int trim = max(1, int(floor(initial * v[ktrim] / 100)));
        trimmed = initial - qty >= trim;
        if (trimmed) {
            if (v[kbe])
                stop = max(stop, avg);
            auto &bars = s.entry.bars;
            if (v[ktrail] && bars.size() > 1)
                stop = max(stop, bars[bars.size() - 2].l);
        }
        if (e.bid <= stop)
            closing = true;
        if (!closing && (trimmed || e.bid < target)) {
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
        if (d.shadow) {
            d.stats().fill(false, count, e.bid, e.symbol, localStamp(logTime()));
            loss += (avg - e.bid) * count;
            qty -= count;
            log("SIM SELL " + to_string(count) + " @ " + price(e.bid) +
                " / " + to_string(qty) + " left");
            d.position = qty ? "Simulated long   " + to_string(qty) + " shares" : "Simulation flat";
            if (!qty)
                complete();
            return;
        }
        auto ticket = e.plan(1, to_string(count), false, fmt(v[kslip], 4), route, now);
        if (!ticket.error.empty()) {
            alarm(ticket.error);
            return;
        }
        exiting = closing;
        ++attempts;
        submit(false, count, ticket.px, now);
    }
    bool exiting = false;
};
} // namespace autom
