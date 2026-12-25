#pragma once
#include "trading/engine.hpp"

inline bool showOrderCancel(const Row &r) {
    return !r.done && r.client == Engine::client && r.id >= 0;
}

// Fit whole fields in priority order. Only working orders with a Cancel button
// need to leave space at the right edge of the second line.
template <class Measure>
string orderDetails(const Row &r, int width, Measure measure) {
    const int available = width - (showOrderCancel(r) ? 66 : 0);
    const bool hasAverage = r.avg > 0;
    const string limit = "Limit " + price(r.limit);
    string text = hasAverage ? "Avg " + price(r.avg) : limit;
    auto append = [&](const string &part) {
        if (part.empty())
            return true;
        string next = text + "  " + part;
        if (measure(next) > available)
            return false;
        text = std::move(next);
        return true;
    };
    if (!append("Filled " + shares(r.filled)) || !append("Left " + shares(r.left)))
        return text;
    if (hasAverage && !r.done && !append(limit))
        return text;
    if (append(r.route) && hasAverage && r.done)
        append(limit);
    return text;
}
