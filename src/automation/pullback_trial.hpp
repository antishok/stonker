#pragma once
#include "automation/strategy.hpp"

namespace autom {
// Opt-in scanner research only. Times are local monotonic receipt milliseconds.
struct PullbackTrial {
    int minimum = 0;
    bool early = false;
    struct Print { uint64_t time; double dollars, bought; };
    deque<Print> prints;
    double dollars = 0, bought = 0, shares = 0;

    void print(uint64_t now, double px, double size, const Market &book) {
        bool buyer = book.bid > 0 && book.ask >= book.bid && now - book.bt <= 2500 &&
                     now - book.at <= 2500 && px > (book.bid + book.ask) * .5 + 1e-8;
        uint64_t window = minimum > 10000 ? 2000 : 1000;
        while (!prints.empty() && now - prints.front().time >= window) {
            auto &old = prints.front();
            dollars -= old.dollars;
            bought -= old.dollars * (old.bought > 0);
            shares -= old.bought;
            prints.pop_front();
        }
        if (prints.empty()) dollars = bought = shares = 0;
        prints.push_back({now, px * size, buyer ? size : 0});
        dollars += px * size;
        if (buyer) {
            bought += px * size;
            shares += size;
        }
    }
    bool accepts() const {
        return shares >= minimum && (minimum <= 10000 || bought >= .60 * dollars);
    }
    bool failed(uint64_t now, uint64_t first, double bid, double avg, double peak, double risk) const {
        if (!early || !first || now - first < 2000 || now - first >= 3000 || risk <= 0 ||
            bid > avg - .25 * risk || peak >= avg + .25 * risk) return false;
        double total = 0, buy = 0;
        for (auto it = prints.rbegin(); it != prints.rend() && now - it->time < 1000; ++it) {
            total += it->dollars;
            if (it->bought > 0) buy += it->dollars;
        }
        return total >= 1000 && buy <= .35 * total;
    }
};
}
