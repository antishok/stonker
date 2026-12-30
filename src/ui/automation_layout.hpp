#pragma once
#include "automation/settings.hpp"

namespace autoLayout {
using namespace autom;
// Presentation order is independent of the config keys and tooltip indices.
enum Page { Monitor, Entry, Filters, Risk, Exit, Shadow, pageCount };
constexpr int shadowId = 116, rowHeight = 36, headingHeight = 43;
struct Group {
    Page page;
    const char *title;
    Setting members[6];
    int count;
};
template<class... Fields>
constexpr Group group(Page page, const char *title, Fields... fields) {
    return {page, title, {fields...}, sizeof...(fields)};
}
constexpr Group groups[] = {
    group(Entry, "Monitoring", kperiod, ktimeout),
    group(Entry, "Price run", krun, klook),
    group(Entry, "Pullback", kminBars, kmaxBars, kdepth),
    group(Entry, "Breakout", ktrigger, kbuffer, kchase, kminPrint),

    group(Entry, "Re-entry cooldown", kcooldownLoss, kcooldownWin),

    group(Filters, "Trend and momentum", kmacd, ksignal, krising, kvwap, kema),
    group(Filters, "Choppy markets", kchopMode, kchop, kchopBars),
    group(Filters, "Volume", kfading, kvolume),
    group(Filters, "Spread", kspread, kspreadCents),
    group(Filters, "High of day and resistance", khod, kroom, kround),

    group(Risk, "Position sizing", ksize, krisk, kshares, kvalue),
    group(Risk, "Stops and loss limits", kstop, kdistance, kstopRun, kslip, kloss),
    group(Risk, "Quotes and orders", kage, kwait),
    group(Risk, "Estimated fees", kfeeCents, kfeeMin),

    group(Exit, "Profit taking", ktarget, ktrim),
    group(Exit, "Profit floor", kfloorStart, kfloorGap),
    group(Exit, "After the first sale", kbe, ktrail, ktrailPeriod),
    group(Exit, "Momentum and time limits", kcross, kmaxTime, kstall, kprogress),

    group(Shadow, "Execution mode", kmode),
    group(Shadow, "Simulated fills", kshadowBook, kshadowDelay, kshadowSlip)
};
struct Layout {
    int height[pageCount]{};
    int y[fieldCount]{};
    int page[fieldCount]{};
    constexpr Layout() {
        for (auto &g : groups) {
            int &top = height[g.page];
            top += headingHeight;
            for (int j = 0; j < g.count; ++j) {
                int i = g.members[j];
                page[i] = g.page;
                y[i] = top;
                top += rowHeight;
            }
        }
    }
};
constexpr Layout layout{};
constexpr bool complete() {
    int seen[fieldCount]{};
    for (auto &g : groups)
        for (int j = 0; j < g.count; ++j)
            ++seen[g.members[j]];
    for (int i = 0; i < fieldCount; ++i)
        if (seen[i] != 1 || !layout.page[i])
            return false;
    return true;
}
static_assert(complete(), "Each automation setting must appear exactly once");
} // namespace autoLayout
