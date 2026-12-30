#pragma once
#include <array>
#include <algorithm>
#include <deque>
#include <memory>
#include <cstdint>
#include <string>
#include <cmath>
#include <cstdlib>
namespace autom {
struct Field {
    const char *name, *title;
    double initial, lo, hi;
    const char *choices = "";
    bool integer = false;
};
#define CH(k, t, d, hi, s)                                                                              \
    Field { #k, t, d, 0, hi, s, true }
#define YES(k, t, d) CH(k, t, d, 1, "Off|On")
#define NUM(k, t, d, l, h)                                                                              \
    Field { #k, t, d, l, h }
#define INT(k, t, d, l, h)                                                                              \
    Field { #k, t, d, l, h, "", true }
inline constexpr Field fields[] = {
    CH(mode, "Execution", 0, 1, "Shadow|Send to connected account"),
    CH(period, "Entry candles", 1, 5, "5 seconds|10 seconds|15 seconds|30 seconds|1 minute|5 minutes"),
    NUM(run, "Minimum run (%)", 3, 0, 500),
    INT(look, "Run lookback (seconds)", 60, 5, 3600),
    INT(minBars, "Minimum pullback bars", 1, 1, 30),
    INT(maxBars, "Maximum pullback bars", 4, 1, 30),
    NUM(depth, "Max retracement (%)", 50, 1, 100),
    CH(trigger, "Break above", 0, 3, "Previous high|Last red high|Pullback resistance|High of day"),
    NUM(buffer, "Entry buffer", 1, 0, 100),
    NUM(chase, "Max chase", 3, 0, 100),
    INT(watchSeconds, "Watch timeout (seconds, 0 off)", 0, 0, 14400),
    CH(shadowBook, "Shadow fills", 1, 1, "Instant full fills|Delayed, displayed size"),
    INT(shadowDelay, "Shadow delay (ms)", 100, 0, 5000),
    NUM(shadowSlip, "Shadow slippage (c/side)", 0, 0, 100),
    YES(macd, "MACD above zero", 1),
    YES(signal, "MACD above signal", 1),
    YES(rising, "Histogram rising", 0),
    YES(vwap, "Above session VWAP", 1),
    YES(ema, "Above EMA 9", 1),
    NUM(hod, "Max below HOD (%, 0 off)", 5, 0, 100),
    NUM(spread, "Max spread (%)", 0.5, 0.01, 25),
    NUM(spreadCents, "Always allow spread up to (c)", 1, 0, 100),
    YES(fading, "Declining pullback volume", 0),
    YES(volume, "Reversal volume > previous", 0),
    NUM(room, "Room to HOD (R, 0 off)", 0, 0, 20),
    NUM(round, "Room to half dollar (c, 0 off)", 0, 0, 49),
    CH(chopMode, "Chop filter", 0, 2, "Off|After a loss|Always"),
    NUM(chop, "Min upward efficiency (%)", 30, 1, 100),
    INT(chopBars, "Chop lookback (entry bars)", 12, 3, 60),
    CH(size, "Sizing", 0, 2, "Fixed risk|Fixed shares|Fixed dollars"),
    NUM(risk, "Risk budget ($)", 20, 0.01, 100000),
    INT(shares, "Share cap / fixed shares", 1000, 1, 1000000),
    NUM(value, "Value cap / fixed dollars", 2000, 1, 10000000),
    NUM(stop, "Below pullback low", 1, 0, 100),
    NUM(distance, "Max stop distance (%)", 3, 0.01, 50),
    NUM(loss, "Daily loss cap ($)", 100, 0.01, 1000000),
    NUM(slip, "Exit allowance", 3, 0, 500),
    INT(age, "Max quote age (ms)", 2500, 250, 10000),
    INT(wait, "Order timeout (ms)", 1500, 250, 15000),
    NUM(feeCents, "Fee per share per side (c)", .5045, 0, 100),
    NUM(feeMin, "Minimum fee per order ($)", 0, 0, 100),
    NUM(target, "First target (R)", 1, 0.1, 50),
    INT(trim, "Sell at target (%)", 50, 1, 100),
    YES(be, "Breakeven after trim", 1),
    YES(trail, "Trail previous low after trim", 1),
    CH(trailPeriod, "Trailing candles", 0, 6, "Same as entry|5 seconds|10 seconds|15 seconds|30 seconds|1 minute|5 minutes"),
    YES(cross, "Exit on MACD cross down", 0),
    INT(maxTime, "Max hold (seconds, 0 off)", 0, 0, 28800),
    INT(stall, "No progress (seconds, 0 off)", 30, 0, 3600),
    NUM(progress, "Progress required (R)", 0.25, 0.01, 20),
    INT(cooldownLoss, "After a loss (seconds)", 60, 0, 14400),
    INT(cooldownWin, "After a profit (seconds)", 0, 0, 14400),
    NUM(stopRun, "Max stop / run (%, 0 off)", 0, 0, 100),
    INT(minPrint, "Min print (shares, 0 off)", 0, 0, 10000000),
    NUM(floorStart, "Activate at (R, 0 off)", 0, 0, 50),
    NUM(floorGap, "Trail by (R)", 1.5, 0.01, 50)};
#undef INT
#undef NUM
#undef CH
#undef YES
enum Setting {
    kmode,
    kperiod,
    krun,
    klook,
    kminBars,
    kmaxBars,
    kdepth,
    ktrigger,
    kbuffer,
    kchase,
    ktimeout,
    kshadowBook,
    kshadowDelay,
    kshadowSlip,
    kmacd,
    ksignal,
    krising,
    kvwap,
    kema,
    khod,
    kspread,
    kspreadCents,
    kfading,
    kvolume,
    kroom,
    kround,
    kchopMode,
    kchop,
    kchopBars,
    ksize,
    krisk,
    kshares,
    kvalue,
    kstop,
    kdistance,
    kloss,
    kslip,
    kage,
    kwait,
    kfeeCents,
    kfeeMin,
    ktarget,
    ktrim,
    kbe,
    ktrail,
    ktrailPeriod,
    kcross,
    kmaxTime,
    kstall,
    kprogress,
    kcooldownLoss,
    kcooldownWin,
    kstopRun,
    kminPrint,
    kfloorStart,
    kfloorGap,
    fieldCount
};
inline constexpr int tabs[] = {kmode, kmacd, ksize, ktarget, fieldCount};
static_assert(sizeof(fields) / sizeof(Field) == tabs[4]);
struct Config {
    bool stopAfterTrade = false;
    std::array<double, tabs[4]> v{};
    std::array<bool, tabs[4]> percent{};
    static bool allowance(int k) {
        return k == kbuffer || k == kchase || k == kstop || k == kslip;
    }
    double fee(int count) const {
        return count > 0 ? std::max(v[kfeeMin], count * v[kfeeCents] / 100.) : 0.;
    }
    int trimShares(int count) const {
        return std::max(1, int(std::floor(count * v[ktrim] / 100)));
    }
    double costsPerShare(int bought, int sold) const {
        return bought > 0 && sold > 0 ? fee(bought) / bought + fee(sold) / sold : 0.;
    }
    bool spreadAllowed(double bid, double ask) const {
        if (!(bid > 0 && ask >= bid && std::isfinite(ask)))
            return false;
        // Allow equality despite subtraction of binary floating-point prices.
        return ask - bid <= std::max(v[kspreadCents], bid * v[kspread]) / 100.0 + 1e-10;
    }
    double offset(int k, double reference) const {
        return v[k] / 100 * (percent[k] ? reference : 1.);
    }
    Config() {
        int j = 0;
        for (auto f : fields)
            v[j++] = f.initial;
    }
    int trailSeconds() const {
        constexpr int choices[] = {0, 5, 10, 15, 30, 60, 300};
        return v[ktrailPeriod] ? choices[int(v[ktrailPeriod])] : seconds();
    }
    int seconds() const {
        constexpr int s[] = {5, 10, 15, 30, 60, 300};
        return s[int(v[1])];
    }
    bool set(int k, const std::string &s) {
        char *end = nullptr;
        double x = strtod(s.c_str(), &end);
        auto f = fields[k];
        bool pct = allowance(k) && *end == '%' && end[1] == 0;
        if (end == s.c_str() || (*end && !pct) || (pct && x >= 100) || !std::isfinite(x) || x < f.lo || x > f.hi ||
            (f.integer && x != std::floor(x)))
            return false;
        percent[k] = pct;
        v[k] = x;
        return true;
    }
    bool loadWatch(const std::string &current, const std::string &legacy) {
        if (!current.empty())
            return set(ktimeout, current);
        if (!set(ktimeout, legacy))
            return false;
        if (v[ktimeout] == 120)
            v[ktimeout] = 0;
        return true;
    }
    bool valid() const { return v[4] <= v[5] && v[3] >= seconds(); }
};
struct DecisionLog {
    using Lines = std::deque<std::string>;
    std::shared_ptr<Lines> lines = std::make_shared<Lines>();
    uint64_t total = 0;
    void append(std::string line) {
        // Worker snapshots share the history until the next decision.
        if (lines.use_count() != 1)
            lines = std::make_shared<Lines>(*lines);
        if (lines->size() == 500)
            lines->pop_front();
        lines->push_back(std::move(line));
        ++total;
    }
    int bottom(int page = 6) const { return int(lines->size()) > page ? int(lines->size()) - page : 0; }
    int top(uint64_t anchor, int page = 6) const {
        auto dropped = total - lines->size();
        if (!anchor || anchor > total)
            return bottom(page);
        if (anchor <= dropped)
            return 0;
        int at = int(anchor - dropped - 1);
        return at < bottom(page) ? at : bottom(page);
    }
};
struct SessionStats {
    DecisionLog fills;
    int qty = 0, trades = 0, wins = 0, losses = 0;
    double avg = 0, realized = 0, trade = 0;
    int group = -1;
    double fees = 0, tradeFees = 0, lastFees = 0, lastGross = NAN, lastCost = 0;
    double tradeCost = 0, sessionCost = 0, lastReturn = NAN;
    double tradeReturn(double open) const {
        return tradeCost > 0 ? 100 * (trade + open) / tradeCost : NAN;
    }
    double sessionReturn(double open) const {
        return sessionCost > 0 ? 100 * (realized + open) / sessionCost : NAN;
    }
    bool incomplete = false;
    void fill(bool buy, int count, double px, const std::string &symbol, const std::string &stamp, double fee = 0);
    void finish(bool closed) {
        if (closed && !qty) {
            lastReturn = tradeReturn(0);
            lastGross = trade;
            lastCost = tradeCost;
            lastFees = tradeFees;
            ++trades;
            if (trade - tradeFees > 1e-7) ++wins;
            if (trade - tradeFees < -1e-7) ++losses;
        }
        // Transferred shares leave automation with their cost basis.
        if (!closed) sessionCost = std::max(0., sessionCost - qty * avg);
        qty = 0;
        avg = trade = tradeCost = tradeFees = 0;
    }
};
struct Display {
    Config activeConfig;
    std::string recordingStatus;
    bool recordingError = false;
    std::array<SessionStats, 3> sessions;
    int mode = 0, firstOrder = -1;
    SessionStats &stats() { return sessions[mode]; }
    bool pendingBuy = false;
    bool haltAlert = false, stopAfterTrade = false;
    bool active = false, exposed = false, alarm = false, shadow = true;
    std::string status = "Idle", metrics, plan, position, filters;
    DecisionLog log;
    std::string feed, watch;
};
} // namespace autom
