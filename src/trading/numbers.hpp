#pragma once
#include "ibkr/wire.hpp"

inline double decimal(string str, double bad = NAN) {
    if (str.empty() || str.find_first_not_of("0123456789.-") != string::npos)
        return bad;
    char *end = nullptr;
    double x = strtod(str.c_str(), &end);
    return *end || !isfinite(x) || abs(x) > 1e12 ? bad : x;
}
inline string fmt(double x, int digits = 2) {
    if (!isfinite(x))
        return "--";
    char b[80];
    snprintf(b, sizeof b, "%.*f", digits, x);
    return b;
}
inline string price(double x) { return fmt(x, x < 1 ? 4 : 2); }
inline string shares(double x) { return fmt(x, x == floor(x) ? 0 : 4); }
