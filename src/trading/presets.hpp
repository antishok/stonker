#pragma once
#include "trading/engine.hpp"
#include <array>
constexpr int N = 15;
enum Kind { Buy, Sell, ExitAll, Trim, CancelTicker, CancelStonker, Disarm, Disabled };
enum Units { FromTicket, FixedShares, FixedUSD, PositionPercent };
struct Preset {
    int kind = Disabled, units = FromTicket, basis = 0;
    string size = "100", cents = "2", route = "", shortcut = "";
    bool global = false;
    string venue(const string &fallback) const { return route.empty() ? fallback : route; }
    string title() const {
        if (kind == Trim)
            return "Trim " + size + "%";
        if (kind == ExitAll)
            return "Exit";
        if (kind == CancelTicker)
            return "Cancel ticker";
        if (kind == CancelStonker)
            return "Cancel stonker";
        if (kind == Disarm)
            return "Disarm";
        if (kind == Disabled)
            return "Unused";
        if (units == PositionPercent)
            return "Sell " + size + "%" + (basis == 2 ? " Ask" : basis == 0 ? " Bid" : " Mid");
        string side = kind == Buy ? "Buy" : "Sell";
        return side + (units == FromTicket ? "" : (units == FixedUSD ? " $" : " ") + size);
    }
    string check() const {
        if (kind < 0 || kind > Disabled || units < 0 || units > (kind == Sell ? PositionPercent : FixedUSD) || basis < 0 || basis > 2)
            return "Invalid preset";
        if (kind >= CancelTicker)
            return "";
        if (!route.empty() &&
            route.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.") != string::npos)
            return "Invalid destination";
        double c = decimal(cents), v = decimal(size);
        if (!(c >= 0 && c <= 10000))
            return "Buffer must be 0 to 10000 cents";
        if ((kind == Trim || units == PositionPercent) && !(v > 0 && v <= 100))
            return "Percentage must be over 0 and at most 100%";
        if (kind <= Sell && units != FromTicket &&
            (!(v > 0) || (units == FixedShares && (trunc(v) != v || v > 1000000))))
            return "Check fixed size";
        return "";
    }
    Ticket plan(const Engine &e, string amount, bool dollars, string fallback, uint64_t now,
                const string &limit = {}) const {
        Ticket bad;
        bad.error = check();
        if (!bad.error.empty())
            return bad;
        int side = kind;
        if (kind == Trim || units == PositionPercent) {
            double h = e.holding();
            if (kind == Sell && !(h > 0)) {
                bad.error = "Percentage sell requires a long position.";
                return bad;
            }
            if (!isfinite(h) || !h || floor(h) != h) {
                bad.error = "Percentage sizing needs a whole-share position.";
                return bad;
            }
            side = h > 0 ? Sell : Buy;
            amount = fmt(max(1.0, floor(abs(h) * decimal(size) / 100 + 1e-9)), 0);
            dollars = false;
        } else if (kind <= Sell && units != FromTicket) {
            amount = size;
            dollars = units == FixedUSD;
        }
        if (side > ExitAll) {
            bad.error = "Not an order.";
            return bad;
        }
        return e.plan(side, amount, dollars, cents, venue(fallback), now, basis, limit);
    }
};
inline array<Preset, N> legacyDefaults() {
    array<Preset, N> p{};
    for (int i = 0; i < 3; i++) {
        p[i].kind = i;
        p[i].shortcut = "CTRL+F" + to_string(i + 1);
    }
    p[2].cents = "5";
    p[3].kind = Trim;
    p[3].size = "25";
    p[3].shortcut = "ALT+1";
    p[4].kind = Trim;
    p[4].size = "50";
    p[4].shortcut = "ALT+2";
    p[5].kind = CancelTicker;
    p[5].shortcut = "CTRL+F4";
    p[6].kind = Disarm;
    p[6].shortcut = "CTRL+F5";
    p[7].kind = Buy;
    p[7].units = FixedShares;
    p[7].size = "100";
    p[8].kind = Buy;
    p[8].units = FixedUSD;
    p[8].size = "500";
    p[9].kind = Sell;
    p[9].units = FixedShares;
    p[9].size = "100";
    p[10].kind = CancelStonker;
    return p;
}
inline array<Preset, N> defaults() {
    array<Preset, N> p{};
    p[0].kind = Buy;
    p[1].kind = Sell;
    p[2].kind = ExitAll;
    p[2].cents = "5";
    for (int i = 0; i < 3; ++i) {
        p[3+i] = {Buy, FixedUSD, 0, to_string(1000 * (i+1)), "5", "", "SHIFT+" + to_string(i+1)};
        string pct = to_string(100 >> i);
        p[6+i] = {Sell, PositionPercent, 0, pct, "5", "", string("CTRL+") + "ZXC"[i]};
        p[9+i] = {Sell, PositionPercent, 2, pct, "0", "", string("CTRL+") + "KL;"[i]};
    }
    p[12].kind = CancelStonker;
    p[12].shortcut = "CTRL+Q";
    p[13].kind = CancelTicker;
    p[14].kind = Disarm;
    return p;
}
inline bool unchangedLegacy(const array<Preset, N> &saved) {
    auto old = legacyDefaults();
    for (int i = 0; i < N; ++i) {
        const auto &a = saved[i], &b = old[i];
        if (a.kind != b.kind || a.units != b.units || a.basis != b.basis ||
            a.size != b.size || a.cents != b.cents || a.route != b.route ||
            a.shortcut != b.shortcut || a.global != b.global)
            return false;
    }
    return true;
}
inline int cancelMatching(Engine &e, bool all) {
    int count = 0;
    for (auto &r : e.rows)
        if (!r.done && r.id >= 0 && r.client == Engine::client && !e.managedRow(r) &&
            (all || r.con == e.con || r.symbol == e.symbol)) {
            e.cancel(r);
            count++;
        }
    e.notice = count
                   ? "Cancel requested for " + to_string(count) + " stonker order(s). Await confirmation."
                   : "No matching stonker orders.";
    return count;
}
