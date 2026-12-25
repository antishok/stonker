#pragma once
#include <array>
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
    NUM(buffer, "Entry buffer (cents)", 1, 0, 100),
    NUM(chase, "Max chase (cents)", 3, 0, 100),
    INT(timeout, "Watch timeout (seconds)", 120, 10, 14400),
    YES(macd, "MACD above zero", 1),
    YES(signal, "MACD above signal", 1),
    YES(rising, "Histogram rising", 0),
    YES(vwap, "Above session VWAP", 1),
    YES(ema, "Above EMA 9", 1),
    NUM(hod, "Max below HOD (%, 0 off)", 5, 0, 100),
    NUM(spread, "Max spread (%)", 0.5, 0.01, 25),
    YES(fading, "Declining pullback volume", 0),
    YES(volume, "Reversal volume > previous", 0),
    NUM(room, "Room to HOD (R, 0 off)", 0, 0, 20),
    NUM(round, "Room to half dollar (c, 0 off)", 0, 0, 49),
    CH(size, "Sizing", 0, 2, "Fixed risk|Fixed shares|Fixed dollars"),
    NUM(risk, "Risk budget ($)", 20, 0.01, 100000),
    INT(shares, "Share cap / fixed shares", 1000, 1, 1000000),
    NUM(value, "Value cap / fixed dollars", 2000, 1, 10000000),
    NUM(stop, "Below pullback low (cents)", 1, 0, 100),
    NUM(distance, "Max stop distance (%)", 3, 0.01, 50),
    NUM(loss, "Daily loss cap ($)", 100, 0.01, 1000000),
    NUM(slip, "Exit allowance (cents)", 3, 0, 500),
    INT(age, "Max quote age (ms)", 2500, 250, 10000),
    INT(wait, "Order timeout (ms)", 1500, 250, 15000),
    NUM(target, "First target (R)", 1, 0.1, 50),
    INT(trim, "Sell at target (%)", 50, 1, 100),
    YES(be, "Breakeven after trim", 1),
    YES(trail, "Trail previous low after trim", 1),
    YES(cross, "Exit on MACD cross down", 0),
    INT(maxTime, "Max hold (seconds, 0 off)", 0, 0, 28800),
    INT(stall, "No progress (seconds, 0 off)", 30, 0, 3600),
    NUM(progress, "Progress required (R)", 0.25, 0.01, 20)};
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
    kmacd,
    ksignal,
    krising,
    kvwap,
    kema,
    khod,
    kspread,
    kfading,
    kvolume,
    kroom,
    kround,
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
    ktarget,
    ktrim,
    kbe,
    ktrail,
    kcross,
    kmaxTime,
    kstall,
    kprogress
};
inline constexpr int tabs[] = {0, 11, 22, 32, 40};
static_assert(sizeof(fields) / sizeof(Field) == tabs[4]);
struct Config {
    std::array<double, tabs[4]> v{};
    Config() {
        int j = 0;
        for (auto f : fields)
            v[j++] = f.initial;
    }
    int seconds() const {
        constexpr int s[] = {5, 10, 15, 30, 60, 300};
        return s[int(v[1])];
    }
    bool set(int k, const std::string &s) {
        char *end = nullptr;
        double x = strtod(s.c_str(), &end);
        auto f = fields[k];
        if (s.empty() || *end || !std::isfinite(x) || x < f.lo || x > f.hi ||
            (f.integer && x != std::floor(x)))
            return false;
        v[k] = x;
        return true;
    }
    bool valid() const { return v[4] <= v[5] && v[3] >= seconds(); }
};
struct Display {
    bool haltAlert = false;
    bool active = false, exposed = false, alarm = false, shadow = true;
    std::string status = "Idle", metrics, plan, position, filters;
    std::array<std::string, 6> log{};
};
} // namespace autom
