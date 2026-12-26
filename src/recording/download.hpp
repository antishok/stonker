#pragma once
#include "automation/strategy.hpp"
#include "recording/writer.hpp"
#include <deque>
#include <memory>

namespace hist {
using Stamp = autom::Stamp;
inline string utc(Stamp seconds, const char *format = "%Y%m%d-%H:%M:%S") {
    time_t t = seconds;
    tm v{};
#ifdef _WIN32
    gmtime_s(&v, &t);
#else
    gmtime_r(&t, &v);
#endif
    char buf[48]{};
    strftime(buf, sizeof buf, format, &v);
    return buf;
}
inline string easternDate(Stamp now) {
    auto open = autom::opening(now);
    return utc(now - (open % 86400 - 14400), "%Y-%m-%d");
}
struct Request {
    string symbol, date, from, to;
    bool priceOnly = false;
    bool range(Stamp &first, Stamp &end) const {
        int y, m, d;
        if (date.size() != 10 || sscanf(date.c_str(), "%4d-%2d-%2d", &y, &m, &d) != 3 || y < 2007 ||
            y > 2099)
            return false;
        tm v{};
        v.tm_year = y - 1900;
        v.tm_mon = m - 1;
        v.tm_mday = d;
        v.tm_hour = 12;
#ifdef _WIN32
        auto noon = _mkgmtime(&v);
#else
        auto noon = timegm(&v);
#endif
        if (utc(noon, "%Y-%m-%d") != date)
            return false;
        auto parse = [&](const string &t) -> Stamp {
            if (t.size() != 5 || t[2] != ':' || t.find_first_not_of("0123456789") != 2 ||
                t.substr(3).find_first_not_of("0123456789") != string::npos)
                return 0;
            int h = stoi(t.substr(0, 2)), min = stoi(t.substr(3));
            if (h < 4 || h > 20 || min >= 60 || (h == 20 && min))
                return 0;
            return autom::opening(noon) + (h - 4) * 3600 + min * 60;
        };
        first = parse(from);
        end = parse(to);
        return first > 0 && first < end;
    }
};
struct Display {
    bool busy = false, error = false;
    int percent = 0;
    string folder, status, detail;
};
class Download {
    Engine &e;
    unique_ptr<recording::Writer> out;
    enum Stage { Lookup, Minute, Fine, Ticks } stage = Lookup;
    struct Tick {
        Stamp time;
        string raw;
    };
    struct Stream {
        deque<Tick> q;
        Stamp cursor = 0, last = 0;
        bool done = false;
        int key = 0;
        uint64_t count = 0;
    };
    Stream streams[2]; // quotes first for a deterministic tie break
    int side = 0, req = 0, con = 0, matches = 0, retries = 0, bars[2]{};
    Stamp first = 0, end = 0, through = 0;
    string sym;
    uint64_t started = 0, sent = 0, next = 0, refresh = 0;
    // The documented small-bar quota is separate from tick paging. Keep a
    // rolling tick history for conservative fallback after a broker rejection.
    deque<uint64_t> tickBudget, barBudget;
    bool cautious = false, priceOnly = false, waiting = false;
    uint64_t paused = 0, pauseStart = 0, pages = 0;
    Stamp estimateAt = 0;
    string estimate;
    map<string, uint64_t> recent;
    bool closing = false;
    uint64_t overlap = 0, reordered = 0, skipped = 0;
    Stamp oldest = 0;
    int stalled = 0;
    string counts() const {
        return to_string(streams[1].count) + " trades   /   " + to_string(streams[0].count) + " quotes";
    }
    string context() const {
        string kind = stage == Lookup ? "contract" : stage == Minute ? "1min" :
                      stage == Fine ? "5sec" : side ? "TRADES" : "BID_ASK";
        string info = "History " + sym + " conId=" + to_string(con) + " " + kind +
                      " req=" + to_string(req) + " rangeUTC=[" + utc(first) + "," + utc(end) + ")";
        if (stage == Ticks)
            info += " cursorUTC=" + utc(streams[side].cursor);
        return info;
    }
    void finish(string why, bool error = true) {
        if (!d.busy || closing)
            return;
        if (error)
            stonkerLog.add("History " + sym + " conId=" + to_string(con) + " rangeUTC=[" +
                           utc(first) + "," + utc(end) + ") trades=" + to_string(streams[1].count) +
                           " quotes=" + to_string(streams[0].count) + " minute_bars=" +
                           to_string(bars[0]) + " five_second_bars=" + to_string(bars[1]) + " " + why);
        closing = true;
        req = 0;
        d.error = error;
        d.status = why;
        d.detail = counts();
        if (!error)
            d.percent = 100;
        out->close(
            why, "trades=" + to_string(streams[1].count) + "\nquotes=" + to_string(streams[0].count) +
                     "\nminute_bars=" + to_string(bars[0]) + "\nfive_second_bars=" + to_string(bars[1]) +
                     "\noverlap_ticks=" + to_string(overlap) +
                     "\nreordered_pages=" + to_string(reordered) + "\n");
    }
    void emit(int id, string stream, const string &body, Stamp t = 0) {
        out->push(id, sym, stream, body, t ? (t - first) * 1000000 : 0);
    }
    void writeTick(int n) {
        using namespace wire;
        auto &stream = streams[n];
        auto &tick = stream.q.front();
        through = tick.time;
        auto prefix = i(1, stream.key);
        if (n)
            emit(99, "last", prefix + i(2, 1) + s(3, tick.raw), through);
        else {
            Msg q(tick.raw);
            for (int j = 0; j < 2; j++) {
                auto size = q.t(5 + j);
                emit(1, "l1", prefix + i(2, 1 + j) + wire::d(3, q.real(3 + j, -1)) + s(4, size),
                     through);
                emit(2, "l1", prefix + i(2, j ? 3 : 0) + s(3, size), through);
            }
        }
        ++stream.count;
        stream.q.pop_front();
    }
    void pageEnd(bool brokerNoData = false) {
        ++pages;
        auto &a = streams[side];
        // Each request starts with an empty queue. Wait for all reply fragments
        // before sorting, so a later fragment can contain an earlier second.
        auto earlier = [](const Tick &x, const Tick &y) { return x.time < y.time; };
        bool shuffled = !is_sorted(a.q.begin(), a.q.end(), earlier);
        if (shuffled) {
            stable_sort(a.q.begin(), a.q.end(), earlier);
            ++reordered;
        }
        if (!brokerNoData && !a.count && a.q.empty() && (!a.last || oldest >= end))
            stonkerLog.add(context() + (!a.last ? " empty tick reply" :
                                       " first tick outside range at " + utc(oldest) + " UTC"));
        if (skipped || shuffled) {
            stonkerLog.add("History " + sym + (side ? " TRADES" : " BID_ASK") +
                           " req=" + to_string(req) + " start=" + utc(a.cursor) +
                           " earliest=" + utc(oldest) + " latest=" + utc(a.last) +
                           " skipped=" + to_string(skipped) + " sorted=" + to_string(shuffled));
        }
        // A nonempty reply containing only older ticks cannot prove end of data.
        // Retry the exact boundary once, respecting the duplicate-request delay.
        if (skipped && a.last < a.cursor) {
            skipped = 0;
            oldest = a.last = 0;
            req = 0;
            if (++stalled > 1)
                finish(string("Incomplete. IBKR repeated earlier ") + (side ? "trades" : "quotes") +
                       " at " + utc(a.cursor) + " UTC.");
            else
                d.status = "Retrying overlapping history page...";
            return;
        }
        skipped = 0;
        oldest = 0;
        stalled = 0;
        if (!a.last || a.last >= end - 1)
            a.done = true;
        else
            a.cursor = a.last + 1; // IBKR includes all ticks in the last second
        a.last = 0;
        req = 0;
        retries = 0;
    }
    void barsEnd(bool brokerNoData = false) {
        if (!brokerNoData && !bars[stage - Minute])
            stonkerLog.add(context() + " no usable warm-up bars");
        emit(108, stage == Minute ? "1min" : "5sec", wire::i(1, req));
        req = 0;
        retries = 0;
        if (stage == Minute)
            stage = Fine;
        else {
            stage = Ticks;
            for (auto &a : streams) {
                a.key = ++e.seq;
                a.cursor = first;
            }
            emit(58, "l1", wire::i(1, streams[0].key) + wire::i(2, 1));
        }
    }
    void receive(int id, const string &data) {
        using namespace wire;
        vector<string> rows;
        Msg m(data, &rows);
        if (id == 4) {
            int code = m.n(3);
            string msg = m.t(4), u = msg;
            for (char &c : u)
                c = char(toupper((unsigned char)c));
            if (code == 2188 || code == 2104 || code == 2106 || code == 2158 || code == 2174)
                return;
            stonkerLog.add(context() + " IB " + to_string(code) + " " + msg);
            if ((code == 162 || code == 165) && stage != Lookup && u.find("PACING") == string::npos &&
                (u.find("NO DATA") != string::npos || u.find("NO HISTORICAL DATA") != string::npos)) {
                if (stage == Ticks)
                    pageEnd(true);
                else
                    barsEnd(true);
                return;
            }
            if (code == 162 && u.find("PACING") != string::npos && retries < 3 &&
                (stage != Ticks || !streams[side].last) &&
                (stage == Ticks || stage == Lookup || !bars[stage - Minute])) {
                if (stage == Ticks)
                    cautious = true;
                ++retries;
                req = 0;
                next = sent + 60000 * retries;
                d.status = "IBKR pacing limit. Retrying automatically.";
                return;
            }
            finish("IB " + to_string(code) + "  " + msg);
            return;
        }
        if (stage == Lookup) {
            if (id == 10) {
                Msg c(m.t(2));
                ++matches;
                if (c.t(2) == sym && c.t(3) == "STK" && c.t(10) == "USD")
                    con = c.n(1);
                emit(id, "contract", data);
            } else if (id == 52) {
                if (matches != 1 || con <= 0) {
                    finish("Check ticker. Expected one US stock.");
                    return;
                }
                emit(id, "contract", data);
                stage = Minute;
                req = 0;
            }
        } else if (stage != Ticks) {
            if (id == 108)
                barsEnd();
            else if (id == 17) {
                string body = i(1, req);
                for (auto &raw : rows) {
                    Msg bar(raw);
                    double t = decimal(bar.t(1));
                    if (t > 0 && t + (stage == Minute ? 60 : 5) <= first) {
                        body += s(2, raw);
                        ++bars[stage - Minute];
                    }
                }
                emit(17, stage == Minute ? "1min" : "5sec", body);
            }
        } else if (id == 97 + side) {
            auto &a = streams[side];
            for (auto &raw : rows) {
                Msg x(raw);
                Stamp t = x.ints[1];
                if (t <= 0 || t > 4102444799LL) {
                    stonkerLog.add("History " + sym + " req=" + to_string(req) +
                                   " invalid time=" + to_string(t));
                    finish("Invalid historical tick timestamp. See stonker.log.");
                    return;
                }
                oldest = oldest ? min(oldest, t) : t;
                a.last = max(a.last, t);
                // Earlier seconds are outside the interval or already committed.
                // Keep every event in a new second, including identical prints.
                if (t < a.cursor) {
                    ++skipped;
                    ++overlap;
                    continue;
                }
                if (t < end)
                    a.q.push_back({t, std::move(raw)});
            }
            if (m.n(3))
                pageEnd();
        }
    }
    void request(uint64_t now) {
        using namespace wire;
        bool tick = stage == Ticks;
        string kind = tick ? (side ? "TRADES" : "BID_ASK") : (stage == Minute ? "1 min" : "5 secs");
        string date = utc(tick ? streams[side].cursor : first);
        string key = sym + " " + kind + " " + date;
        int cost = tick ? (side ? 1 : 2) : (stage == Fine ? 1 : 0);
        auto &budget = tick ? tickBudget : barBudget;
        while (!budget.empty() && now - budget.front() >= 601000)
            budget.pop_front();
        for (auto it = recent.begin(); it != recent.end();)
            if (now - it->second >= 15500)
                it = recent.erase(it);
            else
                ++it;
        bool quota = cost && (!tick || cautious) && budget.size() + cost > 55;
        if (quota)
            next = max(next, budget[budget.size() + cost - 56] + 601000);
        if (recent.count(key))
            next = max(next, recent[key] + 15500);
        if (now < next) {
            if (next - now > 1100 || waiting) {
                if (!waiting)
                    pauseStart = now;
                waiting = true;
                string reason = retries ? "IBKR pacing. Retry in "
                                : quota ? "stonker pacing. Resume in "
                                        : "Repeat request. Retry in ";
                d.status = reason + to_string((next - now + 999) / 1000) + "s";
            }
            return;
        }
        if (waiting) {
            paused += now - pauseStart;
            waiting = false;
        }
        recent[key] = now;
        while (cost--)
            budget.push_back(now);
        sent = now;
        next = now + 1100;
        req = ++e.seq;
        auto body = i(1, req) + s(2, stock(sym, "SMART", con)) + s(3, date);
        d.status = "Downloading " + sym + "   /   " + kind;
        if (tick)
            e.send(96, body + i(5, 1000) + s(6, kind) + i(7, 0) + i(8, priceOnly && !side));
        else
            e.send(20, body + s(4, kind) + s(5, stage == Minute ? "2 D" : "3600 S") + i(6, 0) +
                           s(7, "TRADES") + i(8, 2));
    }

  public:
    Display d;
    explicit Download(Engine &engine) : e(engine) {}
    void start(const Request &r, const string &dir, uint64_t now) {
        if (d.busy)
            return;
        d = {};
        d.error = true;
        if (!e.ready()) {
            d.status = "Connect to TWS or Gateway first.";
            return;
        }
        if (!r.range(first, end)) {
            d.status = "Enter YYYY-MM-DD and a time range within 04:00 to 20:00 ET.";
            return;
        }
        if (end > e.broker.seconds(now)) {
            d.status = "Choose a range that has already ended in New York.";
            return;
        }
        sym = r.symbol;
        if (sym.empty() || sym.size() > 12 ||
            sym.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789. ") != string::npos ||
            sym.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") == string::npos) {
            d.status = "Enter a US stock ticker.";
            return;
        }
        for (auto &a : streams)
            a = Stream{};
        overlap = reordered = skipped = 0;
        oldest = 0;
        stalled = 0;
        priceOnly = r.priceOnly;
        pages = paused = 0;
        waiting = false;
        estimate.clear();
        estimateAt = through = first;
        stage = Lookup;
        matches = con = retries = bars[0] = bars[1] = 0;
        closing = false;
        started = sent = now;
        refresh = 0;
        try {
            out = make_unique<recording::Writer>(
                recording::fs::path(dir) / "Recordings",
                "symbols=" + sym + "\napi=" + to_string(e.protocol) +
                    "\nmode=historical\nignore_size_only=" + to_string(priceOnly) +
                    "\nclock_source=ibkr_sec\nend_exclusive_utc_us=" + to_string(end * 1000000) +
                    "\nsynthetic_l1=1\nsame_second=quotes_before_trades\n",
                first * 1000000, "_history_" + sym + "_" + to_string(recording::micros()));
        } catch (...) {
            d.status = "Cannot start download writer.";
            return;
        }
        d.folder = out->folder;
        d.busy = true;
        d.error = false;
        d.status = "Looking up " + sym;
        e.historyReply = [this](int id, int key, const string &body) {
            if (!req || key != req ||
                (id != 4 && id != 10 && id != 52 && id != 17 && id != 108 && id != 97 && id != 98))
                return false;
            try {
                receive(id, body);
            } catch (...) {
                finish("Invalid IBKR history response.");
            }
            return true;
        };
        req = ++e.seq;
        e.send(9, wire::i(1, req) + wire::s(2, wire::stock(sym, "SMART")));
    }
    void cancel(string why = "Cancelled") { finish(why); }
    bool update(uint64_t now) {
        if (!d.busy)
            return false;
        if (out->failed || out->overflow) {
            finish("Download file error");
            d.error = true;
            d.status = "Download file error. Check space and permissions.";
        }
        if (closing) {
            e.historyReply = {};
            if (out->finished) {
                out.reset();
                d.busy = false;
                return true;
            }
            return false;
        }
        if (req && now - sent > 90000)
            finish("IBKR history request timed out. Download incomplete.");
        if (!req && !closing) {
            if (stage == Ticks) {
                for (int batch = 0; batch < 512; batch++) {
                    auto &q = streams[0], &t = streams[1];
                    if (q.q.empty() && !q.done) {
                        side = 0;
                        request(now);
                        break;
                    }
                    if (t.q.empty() && !t.done) {
                        side = 1;
                        request(now);
                        break;
                    }
                    if (t.q.empty() && q.q.empty()) {
                        if (!q.count || !t.count)
                            finish("Incomplete. Missing trades or quotes.");
                        else if (!bars[0] || !bars[1])
                            finish("Ticks saved. Missing warm-up candles.");
                        else
                            finish("Saved historical data for " + sym, false);
                        break;
                    }
                    writeTick(q.q.empty() || (!t.q.empty() && t.q.front().time < q.q.front().time));
                }
            } else if (stage != Lookup)
                request(now);
        }
        if (!closing && now >= refresh) {
            refresh = now + 300;
            d.percent = int(100 * (through - first) / (end - first));
            auto et = through - autom::opening(first) + 4 * 3600;
            d.detail = utc(et, "%H:%M:%S") + " ET  /  " + to_string(d.percent) + "%  /  " + counts();
            if (!waiting && through > estimateAt && pages >= 4) {
                estimateAt = through;
                auto sec = (now - started - paused) * (end - through) / (through - first) / 1000;
                estimate = "  /  ETA ~" + to_string(sec / 60) + "m " + to_string(sec % 60) + "s";
            }
            if (!waiting && !cautious)
                d.detail += estimate;
            return true;
        }
        return false;
    }
};
} // namespace hist
