#pragma once
#include "config/advanced.hpp"
#include <cstdint>
#include <string>

// Decimal ticks avoid accumulating floating-point error on long holds.
inline std::string stepped(const std::string &text, bool price, bool dollars, int direction, int units) {
    if (text.find_first_not_of("0123456789.") != std::string::npos || text == "." ||
        text.size() > (price ? 64u : 12u))
        return text;
    auto dot = text.find('.');
    std::string whole = text.substr(0, dot);
    std::string fraction = dot == std::string::npos ? "" : text.substr(dot + 1);
    if (fraction.find('.') != std::string::npos || (price && fraction.size() > 4))
        return text;
    if (!price && !dollars && fraction.find_first_not_of('0') != std::string::npos)
        return text;
    int64_t n = 0;
    for (char c : whole) {
        n = n * 10 + c - '0';
        if (n > 999999999999LL)
            return text;
    }
    if (price) {
        fraction.resize(4, '0');
        for (char c : fraction)
            n = n * 10 + c - '0';
    }
    n += direction * int64_t(units) * (price ? 100 : 1);
    if (price) {
        if (n <= 0 || n >= 100000000000LL)
            return text;
        fraction = std::to_string(10000 + n % 10000).substr(1);
        while (fraction.size() > 2 && fraction.back() == '0')
            fraction.pop_back();
        return std::to_string(n / 10000) + "." + fraction;
    }
    if (n < 0 || (n == 0 && fraction.find_first_not_of('0') == std::string::npos) ||
        (!dollars && n > 1000000))
        return text;
    std::string result = std::to_string(n) + (dollars && !fraction.empty() ? "." + fraction : "");
    return result.size() <= 12 ? result : text;
}
struct SpinHold {
    int field = 0, direction = 0;
    bool mouse = false;
    uint64_t start = 0, next = 0;
    void begin(int index, int dir, bool byMouse, uint64_t now, const Advanced &settings) {
        field = index;
        direction = dir;
        mouse = byMouse;
        start = now;
        next = now + settings.delay();
    }
    bool due(uint64_t now, const Advanced &settings) {
        if (!field || now < next)
            return false;
        auto age = now - start;
        // Schedule from this tick, never replay missed steps after a UI stall.
        next = now + settings.interval(age);
        return true;
    }
};
