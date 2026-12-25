#pragma once
#include <array>
#include <string>
#include <algorithm>
#include <cstdint>

struct Advanced {
    // Size steps are whole units. Price steps are stored in cents.
    std::array<int, 6> steps{1, 10, 100, 1, 10, 100};
    enum Option { Delay, Seed, Select, Wheel, Complete, Focus, Closed, History, Tooltip, Count };
    std::array<int, Count> options{2, 0, 1, 0, 1, 0, 1, 0, 2};
    inline static constexpr int limits[] = {6, 5, 2, 2, 2, 3, 2, 3, 6};
    inline static constexpr const char *keys[] = {"holdDelay",  "priceSeed",      "selectOnFocus",
                                                  "wheelStep",  "inlineComplete", "focusAfterTicker",
                                                  "showClosed", "orderHistory",   "tooltipDelay"};
    int tooltipDelay() const {
        constexpr int ms[] = {100, 250, 500, 750, 1000, -1};
        return ms[options[Tooltip]];
    }
    int focusField() const { return options[Focus] == 1 ? 1 : options[Focus] == 2 ? 7 : 0; }
    bool showPosition(bool closed) const { return !closed || options[Closed]; }
    bool showOrder(bool done, const std::string &symbol, const std::string &active) const {
        return !done || options[History] == 0 ||
               (options[History] == 1 && !active.empty() && symbol == active);
    }
    inline static constexpr const char *stepKeys[] = {"sizeStep",  "sizeShift",  "sizeCtrl",
                                                      "priceStep", "priceShift", "priceCtrl"};
    static int modifier(bool shift, bool ctrl) { return ctrl ? 2 : shift ? 1 : 0; }
    int step(bool price, int mod) const { return steps[(price ? 3 : 0) + mod]; }
    static int parse(std::string text, bool price) {
        if (text.empty() || text.size() > 12 ||
            text.find_first_not_of("0123456789.") != std::string::npos)
            return 0;
        auto dot = text.find('.');
        if (dot != std::string::npos) {
            if (!price || text.find('.', dot + 1) != std::string::npos || text.size() - dot > 3 ||
                dot + 1 == text.size())
                return 0;
            text += std::string(3 - (text.size() - dot), '0');
            text.erase(dot, 1);
        } else if (price)
            text += "00";
        int n = 0;
        for (char c : text) {
            n = n * 10 + c - '0';
            if (n > 1000000)
                return 0;
        }
        return n;
    }
    std::string display(int i) const {
        int n = steps[i];
        return i < 3 ? std::to_string(n)
                     : std::to_string(n / 100) + "." + std::to_string(100 + n % 100).substr(1);
    }
    int delay() const {
        constexpr int delays[] = {150, 250, 400, 500, 750, 1000};
        return delays[options[Delay]];
    }
    int interval(uint64_t held) const {
        // Fixed acceleration after the initial hold delay, from about 7 to 25 steps/s.
        constexpr int ramp = 3500;
        uint64_t elapsed = held > uint64_t(delay()) ? held - delay() : 0;
        if (elapsed >= ramp)
            return 40;
        return 142 - 102 * int(elapsed) / ramp;
    }
    template <class Read> void load(Read read) {
        *this = Advanced{};
        for (int i = 0; i < 6; i++) {
            int n = parse(read(stepKeys[i], display(i)), i >= 3);
            if (n)
                steps[i] = n;
        }
        for (int i = 0; i < Count; i++) {
            auto raw = read(keys[i], std::to_string(options[i]));
            for (int j = 0; j < limits[i]; j++)
                if (raw == std::to_string(j))
                    options[i] = j;
        }
    }
    template <class Write> void save(Write write) const {
        for (int i = 0; i < 6; i++)
            write(stepKeys[i], display(i));
        for (int i = 0; i < Count; i++)
            write(keys[i], std::to_string(options[i]));
    }
};
