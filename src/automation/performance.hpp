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
inline void SessionStats::fill(bool buy, int count, double px, const string &symbol, const string &stamp) {
    if (count <= 0 || px <= 0 || !isfinite(px) || (!buy && count > qty)) {
        incomplete = true;
        return;
    }
    double gain = 0;
    if (buy) {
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
                 col(to_string(count), 9) + col("$" + fmt(px, 4), 12) +
                 col(buy ? "--" : money(gain), 13) + to_string(qty));
}
} // namespace autom
