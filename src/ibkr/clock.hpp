#pragma once
#include <chrono>
#include <cstdint>
#include <string>
#include <algorithm>

// One instance per TWS connection. "now" is the same monotonic millisecond
// counter used for socket receipt, quote ages and order timeouts.
struct BrokerClock {
    static constexpr uint64_t refresh = 60000, expiry = 300000;
    static int64_t pcUs() {
        using namespace std::chrono;
        return duration_cast<microseconds>(system_clock::now().time_since_epoch()).count();
    }
    uint64_t sent = 0, due = 0, sampled = 0, rtt = 0;
    int pending = 0;
    bool coarse = false;
    int64_t base = 0, adjustment = 0, offsetMs = 0;
    bool fresh(uint64_t now) const { return base && now >= sampled && now - sampled < expiry; }
    // Keep projecting the last good sample for existing positions even if
    // refresh fails. Slew small corrections so the clock never steps back.
    int64_t ms(uint64_t now) const {
        if (!base)
            return pcUs() / 1000;
        int64_t age = now >= sampled ? int64_t(now - sampled) : 0;
        return base + age + std::clamp<int64_t>(adjustment, -(age / 50), age / 50);
    }
    int64_t seconds(uint64_t now) const { return ms(now) / 1000; }
    std::string label(uint64_t now) const {
        if (!base)
            return "PC clock / waiting for IBKR";
        if (!fresh(now))
            return "IBKR clock / stale";
        return std::string(coarse ? "IBKR (1s) " : "IBKR ") + (offsetMs >= 0 ? "+" : "") +
               std::to_string(offsetMs) + " ms vs PC";
    }
    // These two callbacks have no request ID. Keep just one request pending.
    int poll(uint64_t now) {
        if (now < due)
            return 0;
        bool fallback = pending == 109;
        sent = now;
        pending = fallback ? 49 : 109;
        due = now + (fallback ? 10000 : 2000);
        return fallback ? 49 : 105;
    }
    bool accept(int id, uint64_t raw, uint64_t now, int64_t pc = pcUs()) {
        if (!pending || id != pending || now < sent)
            return false;
        bool secondsOnly = id == 49;
        if (now - sent > 500 || !raw || raw > (secondsOnly ? 4102444800ULL : 4102444800000ULL))
            return false;
        int64_t epoch = secondsOnly ? int64_t(raw) * 1000 + 500 : int64_t(raw);
        epoch += int64_t(now - sent) / 2;
        if (epoch < 1577836800000LL)
            return false;
        int64_t prior = base ? ms(now) : epoch;
        if (epoch - prior > 1500 || prior - epoch > 1500)
            return false;
        base = prior;
        adjustment = epoch - prior;
        sampled = now;
        rtt = now - sent;
        coarse = secondsOnly;
        offsetMs = epoch - pc / 1000;
        pending = 0;
        due = now + refresh;
        return true;
    }
};
