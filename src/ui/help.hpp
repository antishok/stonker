#pragma once
#include "automation/settings.hpp"
#include "config/advanced.hpp"
#include <cstdint>
#include <string>

namespace help {
struct Hover {
    std::string text;
    uint64_t since = 0;
    bool update(const std::string &next, uint64_t now, int delay) {
        if (next != text) {
            text = next;
            since = now;
        }
        return delay >= 0 && !text.empty() && now - since >= uint64_t(delay);
    }
};
inline constexpr const char *automation[] = {
    "Shadow simulates orders locally using the selected fill model. Send uses your connected paper or live account. Live "
    "starts require confirmation.",
    "Groups trades into candles for pullbacks. Set trailing candles separately in Exit. MACD and EMA always use one-minute "
    "candles.",
    "Minimum rise from the lowest price in the lookback to the peak. A move from $5 to $5.15 is 3%.",
    "How far back from the peak to look for the start of the run. Use at least one entry candle.",
    "Wait for this many completed candles with equal or lower highs after the peak. The forming "
    "reversal candle does not count.",
    "Skip the setup once the pullback lasts more than this many completed candles.",
    "Maximum share of the run given back, including the forming candle. A drop from $5 to $4.50 after a "
    "$4 to $5 run gives back 50%.",
    "Choose the high a trade must clear. Resistance is the highest pullback bar. High of day uses the "
    "session high before the reversal candle.",
    "Cents or percent of the selected high added to trigger a buy. The minimum is one price tick, even at "
    "zero.",
    "Maximum cents or percent above the trigger. At a $5 trigger and 3 cents, the buy limit is "
    "$5.03.",
    "Seconds from Start to wait for an entry in any mode. Zero disables the timer. Open trades stay managed.",
    "Delayed uses displayed size and checks the book again after the delay. Partial buys cancel the rest. "
    "Instant uses the full quantity at the current quote. Shadow only.",
    "Delay before each simulated buy or sale in delayed mode. The price and displayed size can change while waiting.",
    "Extra adverse cents per share on each delayed fill, capped at the order limit. Zero still includes the spread and latency.",
    "Require the 12-period EMA to be above the 26-period EMA on completed one-minute candles.",
    "Require MACD above its 9-period signal line. This means a positive histogram, even if MACD itself "
    "is negative.",
    "Require the last completed MACD histogram bar to be higher than the preceding one. Both can still "
    "be negative.",
    "Require the latest trade above the volume-weighted average price since 04:00 New York time.",
    "Require the latest trade above the 9-period exponential moving average of completed one-minute "
    "closes.",
    "Skip entries farther than this percentage below the high since 04:00 ET. Zero disables the filter.",
    "Accept spreads up to this percentage of the bid or within the cents allowance below.",
    "A spread at or below this many cents passes even when it exceeds Max spread (%). "
    "Use 0 for percentage only. Other entry checks still apply.",
    "Each completed pullback candle must have less volume than the candle before it, starting with the "
    "peak candle.",
    "The forming reversal candle must already have traded more volume than the entire previous candle.",
    "When below the prior high of day, require this much upside from the buy limit. One R includes fees and the limit "
    "minus the stop. Zero disables the check.",
    "Skip a trade when the next whole or half dollar is too close to the buy limit. Enter cents, or "
    "zero to disable.",
    "After a loss checks new entries until a non-losing trade closes or monitoring restarts. "
    "Uses net after fees. Pending broker fees are estimated. Always checks every setup, including Buy now.",
    "Skip sideways or falling runs. Net upward movement divided by total close-to-close movement "
    "through the peak candle. A steady rise scores 100%. Flat or falling prices score 0%.",
    "Completed entry candle changes ending at the peak, excluding the pullback. 12 changes at 5 seconds "
    "cover one minute. With the filter enabled, gaps or insufficient history pause entries.",
    "Fixed risk calculates shares from the budget. Fixed shares and dollars use their respective caps. "
    "All modes enforce every cap.",
    "Maximum planned loss per trade in dollars. Sizing includes fees and exit allowance. A gap or missed "
    "fill can cost more.",
    "Maximum whole shares to buy. In Fixed shares mode this is also the requested quantity.",
    "Maximum position value at the buy limit. Fixed dollars uses this amount and rounds down to whole "
    "shares.",
    "Distance in cents or percent below the pullback low, including the reversal "
    "candle. No stop is sent to IBKR.",
    "Skip trades where the distance from buy limit to stop exceeds this percentage of the limit.",
    "Daily loss cap includes fees. Pending broker fees use estimates until "
    "reported. Wins do not restore the budget.",
    "Cents or percent below the bid for each sell limit. Risk sizing uses the stop as reference. A retry "
    "can use a lower bid.",
    "For entry, bid, ask and Last must each be recent. A live price or positive size update "
    "refreshes that side only. A stale bid can delay a local exit.",
    "How long to wait before requesting cancellation of an unfinished order. stonker waits for "
    "confirmation before replacing an exit.",
    "Cents per share on every buy and sell. Used for Shadow fees and for sizing, targets and "
    "breakeven in all modes. Broker P&L uses reported fees.",
    "Minimum USD commission for each order, including each separate sale. Set both fees to zero "
    "for the previous planning rules.",
    "Target covers estimated entry and sale fees plus this multiple of risk including round-trip fees.",
    "Percentage of the original filled shares to sell at the first target. Rounded down, with a minimum "
    "of one share.",
    "After the trim, raise the remaining stop to entry plus estimated fees, rounded up. "
    "Execution slippage can still cause a loss.",
    "After the target sale, raise the remaining stop to the previous completed trailing candle's low "
    "whenever that low is higher.",
    "Interval for the previous low after trimming. Same as entry follows Entry candles. "
    "A longer interval can give back more profit. The initial stop and breakeven are unchanged.",
    "Exit when MACD crosses below its signal line on a completed one-minute candle.",
    "Request an exit this many seconds after the first fill, even if the target has not been reached. "
    "Zero disables the timer.",
    "Exit after this many seconds from the first fill if the best observed bid has not reached the "
    "required progress. Zero disables this check.",
    "Minimum gain the bid must reach before the no-progress timer expires. With 20 cents of initial "
    "risk, 0.25R means 5 cents.",
    "Wait after a net loss, starting when flat. Zero disables the pause. Signals during the wait "
    "are discarded. The watch timeout keeps running.",
    "Wait after a net profit, starting when flat. Zero disables the pause. Breakeven has no pause. "
    "Estimated fees are corrected when broker commissions arrive.",
    "Skip entries when the buy limit minus the initial stop exceeds this percentage of the price run. "
    "At 40%, a 20-cent run allows an 8-cent stop distance. Zero disables this check. "
    "Max stop distance still applies.",
    "Wait for one trade of at least this many shares at or above the breakout trigger in the same entry "
    "candle. Smaller trades still update indicators and stops. Zero disables the filter. Applies to "
    "automatic entries in Shadow, Paper and Live, including Scanner Shadow.",
    "Raise the local stop once the best bid since entry reaches this many R above estimated breakeven. "
    "Works before and after the first sale in all modes. Zero disables the profit floor.",
    "Distance in initial R behind the highest bid. With activation at 2.5R and a gap of 1.5R, the stop "
    "starts at +1R. It never moves down or below estimated breakeven once active. Fills can be lower."};
static_assert(sizeof(automation) / sizeof(*automation) == autom::tabs[4]);
inline constexpr const char *advanced[] = {
    "Wait this long before holding an arrow starts repeating size or price changes.",
    "When the limit is blank, the first arrow step starts from this quote. Manual only requires you to "
    "type a price first.",
    "Select the entire size or price when the field gets focus so typing replaces the value.",
    "Allow the mouse wheel to change size or price over the field. Shift and Ctrl use their own steps.",
    "Complete typed ticker prefixes from recent symbols. Keep typing to replace the suggested suffix.",
    "Choose which field receives keyboard focus after you load a ticker with Enter.",
    "Keep positions with zero shares in the portfolio so you can review their session results.",
    "Filter completed orders by the loaded ticker or hide them. Working orders always remain visible.",
    "How long to hover before help appears in Settings and Automation. Choose Off to hide tips. Changes "
    "apply on Save."};
static_assert(sizeof(advanced) / sizeof(*advanced) == Advanced::Count);
} // namespace help
