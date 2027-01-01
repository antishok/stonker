#pragma once
#include "automation/strategy.hpp"
#include <memory>

namespace autom {
// Opt-in scanner research only. Times are local monotonic receipt milliseconds.
struct BuyingWindow {
    uint64_t lastSerial = 0;
    struct Print { uint64_t time; double dollars, bought; };
    deque<Print> prints;
    double dollars = 0, bought = 0, shares = 0;

    void print(uint64_t now, double px, double size, const Market &book, uint64_t window, uint64_t serial) {
        // Serial identifies a callback. Equal timestamps can contain different prints.
        if (serial && serial == lastSerial) return;
        lastSerial = serial;
        bool buyer = book.bid > 0 && book.ask >= book.bid && now - book.bt <= 2500 &&
                     now - book.at <= 2500 && px > (book.bid + book.ask) * .5 + 1e-8;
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
};
struct PullbackTrial {
    int minimum = 0;
    bool early = false;
    shared_ptr<BuyingWindow> flow = make_shared<BuyingWindow>();
    void print(uint64_t now, double px, double size, const Market &book, uint64_t serial=0) {
        flow->print(now, px, size, book, minimum > 10000 ? 2000 : 1000, serial);
    }
    bool accepts() const {
        return flow->shares >= minimum && (minimum <= 10000 || flow->bought >= .60 * flow->dollars);
    }
    bool failed(uint64_t now, uint64_t first, double bid, double avg, double peak, double risk) const {
        if (!early || !first || now - first < 2000 || now - first >= 3000 || risk <= 0 ||
            bid > avg - .25 * risk || peak >= avg + .25 * risk) return false;
        double total = 0, buy = 0;
        for (auto it = flow->prints.rbegin(); it != flow->prints.rend() && now - it->time < 1000; ++it) {
            total += it->dollars;
            if (it->bought > 0) buy += it->dollars;
        }
        return total >= 1000 && buy <= .35 * total;
    }
};
}
