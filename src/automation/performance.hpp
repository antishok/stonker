#pragma once
#include "automation/settings.hpp"
#include "trading/numbers.hpp"
#include <ctime>

namespace autom {
inline string localStamp(time_t now) {
    tm t{};
#ifdef _WIN32
    localtime_s(&t, &now);
#else
    localtime_r(&now, &t);
#endif
    char stamp[16]{};
    strftime(stamp, sizeof stamp, "%H:%M:%S", &t);
    return stamp;
}
inline string money(double x) {
    if (!isfinite(x)) return "--";
    return string(x <= -.005 ? "-$" : x >= .005 ? "+$" : "$") + fmt(abs(x));
}
inline string returnText(double pct) {
    return !isfinite(pct) ? "--" : (pct >= .005 ? "+" : "") + fmt(abs(pct) < .005 ? 0 : pct) + "%";
}
inline void SessionStats::fill(bool buy, int count, double px, const string &symbol, const string &stamp, double fee) {
    if (count <= 0 || px <= 0 || !isfinite(px) || (!buy && count > qty)) {
        incomplete = true;
        return;
    }
    fees += fee;
    tradeFees += fee;
    double gain = 0;
    if (buy) {
        sessionCost += count * px;
        tradeCost += count * px;
        avg = (avg * qty + count * px) / (qty + count);
        qty += count;
    } else {
        gain = (px - avg) * count;
        realized += gain;
        trade += gain;
        qty -= count;
    }
    auto col = [](string s, size_t n) { return s + string(s.size() < n ? n - s.size() : 1, ' '); };
    fills.append(stamp + "  " + col(symbol, 13) + (buy ? "BUY   " : "SELL  ") +
                 col(to_string(count), 8) + col("$" + fmt(px, 4), 11) +
                 col(buy ? "--" : money(gain), 11) + col(to_string(qty), 8) +
                 (!buy && !qty && !incomplete ? returnText(tradeReturn(0)) : "--"));
}
} // namespace autom
