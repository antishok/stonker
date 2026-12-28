#pragma once
#include "trading/engine.hpp"
namespace autom {
using Stamp = long long;
// Session timestamps are UTC seconds. Apply US DST rules for the trading date.
inline Stamp opening(Stamp stamp) {
    time_t raw = stamp - 5 * 3600;
    tm t{};
#ifdef _WIN32
    gmtime_s(&t, &raw);
#else
    gmtime_r(&raw, &t);
#endif
    int sunday = t.tm_mday - t.tm_wday;
    bool dst = (t.tm_mon > 2 && t.tm_mon < 10) || (t.tm_mon == 2 && sunday >= 8) ||
               (t.tm_mon == 10 && sunday < 1);
    return raw / 86400 * 86400 + (dst ? 8 : 9) * 3600;
}
struct Bar {
    Stamp t = 0;
    double o = 0, h = 0, l = 0, c = 0, v = 0, pv = 0;
    void add(const Bar &b) {
        if (!o) {
            *this = b;
            return;
        }
        h = max(h, b.h);
        l = min(l, b.l);
        c = b.c;
        v += b.v;
        pv += b.pv;
    }
};
struct Series {
    int period = 60;
    vector<Bar> bars;
    void add(Bar b) {
        b.t -= b.t % period;
        if (bars.empty() || bars.back().t < b.t)
            bars.push_back(b);
        else if (bars.back().t == b.t)
            bars.back().add(b);
    }
};
struct Plan {
    double trigger = 0, stop = 0, limit = 0, depth = 0;
    int count = 0, qty = 0;
    double low = 0, perShare = 0, budget = 0, exitAllowance = 0, byRisk = 0, byValue = 0;
    Stamp pattern = 0;
    string detail;
    string reason = "Waiting for pullback";
};
inline string spreadDetail(const Config &cfg, double bid, double ask) {
    if (!(bid > 0 && ask >= bid && isfinite(ask)))
        return "Invalid bid/ask";
    auto compact = [](double value) {
        string text = fmt(value, 4);
        while (text.back() == '0' && text.size() - text.find('.') > 3)
            text.pop_back();
        return text;
    };
    double cents = (ask - bid) * 100;
    string detail = compact(cents / bid) + "% (" + compact(cents) + "c) / max " +
                    compact(cfg.v[kspread]) + "%";
    if (cfg.v[kspreadCents] > 0)
        detail += " or " + compact(cfg.v[kspreadCents]) + "c";
    return detail;
}
struct Strategy {
    Config cfg;
    Series minutes, entry, trailing;
    Stamp start = 0, latest = 0, closed = 0, missed = 0;
    double high = 0, pv = 0, vol = 0, ema = 0, fast = 0, slow = 0, macd = 0, signal = 0, prev = 0;
    int samples = 0;
    bool lastTradeLost = false;
    bool filterChop() const {
        return cfg.v[kchopMode] == 2 || (cfg.v[kchopMode] == 1 && lastTradeLost);
    }
    void seed(Stamp session, Config c) {
        start = session;
        lastTradeLost = false;
        cfg = c;
        entry.period = c.seconds();
        trailing.period = c.trailSeconds();
    }
    void close(double p) {
        auto update = [&](double &x, int n, double y) { x = samples ? x + (y - x) * 2 / (n + 1) : y; };
        prev = macd - signal;
        update(fast, 12, p);
        update(slow, 26, p);
        update(ema, 9, p);
        macd = fast - slow;
        update(signal, 9, macd);
        ++samples;
    }
    void add(Bar b) {
        if (b.t < latest)
            return;
        latest = b.t;
        if (!minutes.bars.empty() && minutes.bars.back().t < b.t - b.t % 60) {
            close(minutes.bars.back().c);
            closed = minutes.bars.back().t;
        }
        minutes.add(b);
        if (b.t < start)
            return;
        high = max(high, b.h);
        pv += b.pv;
        vol += b.v;
        if (entry.bars.empty() || entry.bars.back().t != b.t - b.t % entry.period)
            missed = 0;
        entry.add(b);
        if (trailing.period != entry.period)
            trailing.add(b);
    }
    double vw() const { return vol > 0 ? pv / vol : 0; }
    // Use only completed session bars up to the peak. The pullback itself is expected to go down.
    double efficiency(int peak, int changes) const {
        const auto &bars = entry.bars;
        int startIndex = peak - changes;
        if (startIndex < 0 || bars[peak].t - bars[startIndex].t != changes * entry.period)
            return NAN;
        double path = 0;
        for (int i = startIndex + 1; i <= peak; ++i)
            path += abs(bars[i].c - bars[i - 1].c);
        return path > 0 ? 100 * max(0., bars[peak].c - bars[startIndex].c) / path : 0.;
    }
    Plan evaluate(double bid, double ask, double tick, double available, double priorHigh,
                  bool force = false) const {
        auto &v = cfg.v;
        auto &b = entry.bars;
        int n = int(b.size()) - 1;
        Plan p;
        auto block = [&](string s) {
            p.reason = s;
            return p;
        };
        if (n < 2)
            return block("Need more session bars");
        const auto &cur = b[n], &last = b[n - 1];
        if (cur.t - last.t != entry.period)
            return block("Gap before reversal");
        int peak = n - 1;
        double resistance = 0, red = 0, low = cur.l;
        bool declining = true;
        // Walk the consecutive lower/equal highs back to the local peak.
        while (peak > 0 && b[peak].h <= b[peak - 1].h) {
            const auto &a = b[peak];
            if (a.t - b[peak - 1].t != entry.period)
                return block("Gap during pullback");
            if (!red && a.c < a.o)
                red = a.h;
            if (a.v >= b[peak - 1].v)
                declining = false;
            low = min(low, a.l);
            resistance = max(resistance, a.h);
            --peak;
            if (++p.count > v[kmaxBars])
                return block("Pullback too long");
        }
        if (p.count < v[kminBars]) {
            p.detail = to_string(p.count) + "/" + to_string(int(v[kminBars])) + " closed bars";
            return p;
        }
        double base = b[peak].l;
        for (int j = peak - 1; j >= 0 && b[peak].t - b[j].t <= v[klook]; --j)
            base = min(base, b[j].l);
        double top = b[peak].h;
        double run = 100 * (top - base) / base;
        if (top <= base || run < v[krun]) {
            p.detail = fmt(run) + "% / min " + fmt(v[krun]) + "%";
            return block("Run too small");
        }
        p.depth = 100 * (top - low) / (top - base);
        if (p.depth > v[kdepth]) {
            p.detail = fmt(p.depth, 1) + "% / max " + fmt(v[kdepth], 1) + "%";
            return block("Pullback too deep");
        }
        if (filterChop()) {
            int changes = int(v[kchopBars]);
            double score = efficiency(peak, changes);
            if (!isfinite(score)) {
                p.detail = "Need " + to_string(changes + 1) + " consecutive closes through peak";
                return block("Chop filter warming up");
            }
            if (score + 1e-8 < v[kchop]) {
                p.detail = fmt(score, 1) + "% efficiency / min " + fmt(v[kchop], 1) + "%";
                return block("Choppy or falling run");
            }
        }
        double level = v[ktrigger] == 1   ? red
                       : v[ktrigger] == 2 ? resistance
                       : v[ktrigger] == 3 ? priorHigh
                                          : last.h;
        if (!level)
            return block("No red candle");
        auto step = [&](double x) { return max(tick, x >= 1 ? .01 : .0001); };
        auto up = [&](double x) { return ceil(x / step(x) - 1e-8) * step(x); };
        auto down = [&](double x) { return floor(x / step(x) + 1e-8) * step(x); };
        p.pattern = cur.t;
        p.low = low;
        p.trigger = up(level + max(step(level), cfg.offset(kbuffer, level)));
        p.stop = down(low - cfg.offset(kstop, low));
        p.limit = down(p.trigger + cfg.offset(kchase, p.trigger));
        double risk = p.limit - p.stop;
        if (p.stop <= 0 || risk <= 0)
            return block("Invalid stop price");
        // Use the same peak and lookback low as Minimum run, before fees or fill slippage.
        if (v[kstopRun] > 0 && risk > (top - base) * v[kstopRun] / 100 + 1e-8) {
            p.detail = fmt(100 * risk / (top - base)) + "% of run / max " + fmt(v[kstopRun]) + "%";
            return block("Stop too wide for run");
        }
        if (100 * risk / p.limit > v[kdistance]) {
            p.detail = fmt(100 * risk / p.limit) + "% / max " + fmt(v[kdistance]) + "%";
            return block("Stop too far");
        }
        p.budget = min(available, v[krisk]);
        p.exitAllowance = cfg.offset(kslip, p.stop);
        p.perShare = risk + p.exitAllowance;
        // Both rate and minimum are lower bounds on each side's commission.
        p.byRisk = max(0., floor(min(p.budget / (p.perShare + 2 * v[kfeeCents] / 100),
                                      (p.budget - 2 * v[kfeeMin]) / p.perShare) + 1e-9));
        p.byValue = floor(v[kvalue] / p.limit);
        double cap = min(v[kshares], p.byValue);
        if (v[ksize] == 0)
            cap = min(cap, p.byRisk);
        p.perShare += cfg.costsPerShare(int(cap), int(cap));
        if (cap < 1 || cap * p.perShare > p.budget + 1e-7)
            return block("Risk / size cap");
        p.qty = int(cap);
        if ((v[kmacd] || v[ksignal] || v[krising] || v[kcross]) && samples < 35)
            return block("Warming MACD");
        if (v[kmacd] && macd <= 0)
            return block("MACD below zero");
        if (v[ksignal] && macd <= signal)
            return block("MACD below signal");
        if (v[krising] && macd - signal <= prev)
            return block("Histogram not rising");
        if (v[kvwap] && (!vol || cur.c <= vw()))
            return block("Below VWAP");
        if (v[kema] && (samples < 9 || cur.c <= ema))
            return block("Below EMA 9");
        if (v[khod] && 100 * (high - cur.c) / high > v[khod])
            return block("Too far below HOD");
        if (v[kfading] && !declining)
            return block("Pullback volume");
        if (v[kvolume] && cur.v <= last.v)
            return block("Reversal volume");
        if (v[kroom] && priorHigh > cur.c && priorHigh - p.limit < cfg.costsPerShare(p.qty, cfg.trimShares(p.qty)) +
                (risk + cfg.costsPerShare(p.qty, p.qty)) * v[kroom])
            return block("Insufficient room to HOD");
        if (v[kround] && (floor(cur.c * 2) + 1) / 2 - p.limit < v[kround] / 100)
            return block("Half-dollar resistance");
        if (!cfg.spreadAllowed(bid, ask)) {
            p.detail = spreadDetail(cfg, bid, ask);
            return block("Spread too wide");
        }
        if (missed == cur.t)
            return block("Missed trigger - wait for next bar");
        if (cur.c > p.limit + 1e-8 || ask > p.limit + 1e-8)
            return block("Chase cap");
        if (!force && cur.c + 1e-8 < p.trigger) {
            p.detail = price(cur.c) + " / trigger " + price(p.trigger);
            return block("Waiting for break");
        }
        if (force && ask <= p.stop)
            return block("Below stop");
        return block("");
    }
};
} // namespace autom
