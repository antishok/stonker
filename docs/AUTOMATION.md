# stonker · Pullback automation

An explicit IBKR trading restriction prevents new entries in Shadow, Paper and Live. If the restriction appears while a position is open, the automation continues managing the exit. An empty eligibility list cannot guarantee that IBKR will accept an order.

This is an experimental build. The Windows binary was cross-compiled. Automated tests use synthetic feeds and broker messages. No Windows UI session, live data subscription or TWS paper/live session was available during development.

## Minimum breakout print

In **Automation → Entry → Breakout**, set **Min print (shares, 0 off)** to the minimum size of a single trade confirming a breakout. Zero preserves the old behavior. For example, at 100, two 50-share trades do not qualify. A 100-share trade at or above the trigger qualifies if the setup still passes. The first crossing itself can qualify. Otherwise Monitor reports **Waiting for minimum print**. Waiting ends if the price falls below the trigger, a required check fails or the entry candle changes. An eligible fresh crossing can start another wait. Small trades still update indicators and trigger stops. Buy now bypasses this automatic entry check.

The saved value applies to Shadow, Paper, Live and Scanner Shadow. **Exit → First target (R)** remains the shared target. Save before starting a new session. For replay, compare an older INI against `--variant print100:minPrint=100,target=2.5`. The saved key is `auto.minPrint`.

## Optional stop distance relative to the run

In **Automation → Risk → Stops and loss limits**, set **Max stop / run (%, 0 off)** to **40** and save. Enter **0** to disable it, the default for existing and new INIs. It applies to new automation entries in Shadow, Paper and Live.

The run is the price rise from the lookback low to the peak before the pullback, using the same prices as Minimum run. The planned distance is the buy limit minus the initial stop, before fees. A 20¢ rise allows up to 8¢ at 40%. A wider stop skips the setup and Monitor shows **Stop too wide for run**. The filter leaves stop prices and open trades unchanged. Both this limit and Max stop distance (%) must pass. Later signals can still qualify.

The INI key is `auto.stopRun`. For offline comparisons use `--variant capped:stopRun=40` with a baseline of zero.

## Automatic recording

Each successful Start creates a separate recording for the automation ticker. The Monitor shows recording status. Stop buying keeps recording through position management. After the session, zip the entire folder under Recordings for analysis. See [file format and timing](RECORDING.md).

## First run

1. Start TWS Paper or Gateway. Connect stonker and load a flat USD stock with no working orders. Check the default route. stonker uses this route throughout the trade. Manual ticket quantity, price, preset overrides and F5 arming are independent.
2. Click **Auto** at the bottom of the ticket. On the **Shadow** tab, leave Execution set to **Shadow**. Review **Entry**, **Filters**, **Risk** and **Exit**. Save applies to all five settings tabs. The popup can be hidden without stopping the worker.
3. Click **Start** or press the automation shortcut (default F6) with stonker or its automation window focused. The monitor requests historical data and live Last trades. Watch the decision log, trigger, estimated risk and stop. The log uses local time. stonker.log uses UTC. F1 focuses the ticker by default. Change either binding in Settings → Hotkeys.
4. **Stop** ends monitoring, or requests cancellation of the unfilled part of an entry. A filled position stays managed. **Exit all** requests a managed exit. **Take over** ends local management and leaves any working orders in place. Immediately check TWS for outstanding orders and shares. Closing the popup just hides it.
5. To test actual API orders in Paper, choose **Shadow → Execution → Send to connected account** and save. That choice persists. Verify PAPER in the monitor. A LIVE account requires a confirmation for each activation. Automation never arms on startup. Both Shadow and Paper automation require real-time quotes and tick-by-tick access, even though the manual Paper ticket accepts delayed quotes.

## Settings groups

| Tab | Sections |
|---|---|
| Entry | Monitoring, price run, pullback, breakout, re-entry cooldown |
| Filters | Trend and momentum, choppy markets, volume, spread, high of day and resistance |
| Risk | Position sizing, stops and loss limits, quotes and orders, estimated fees |
| Exit | Profit taking, after the first sale, momentum and time limits |
| Shadow | Execution mode, simulated fills |

Use the scrollbar, mouse wheel or Page Up and Page Down. Each tab remembers its scroll position while the window stays open. The top tabs and bottom actions stay in place. The Shadow tab contains the execution selector. Opening the tab itself does not change the execution mode.

## Shadow fills

**Shadow → Shadow fills** defaults to **Delayed, displayed size**. Shadow sends market data requests only. The delay and extra slippage settings have no effect on Paper or Live orders.

- **Shadow delay** defaults to 100 ms for each simulated order. When the delay expires, the worker checks the latest available quote. Stop cancels a pending buy.
- Automatic entries require a fresh ask at or above the trigger and within the original limit. Buy now can bypass the trigger. The spread and stop checks still apply. A missing ask size or a failed check skips the buy and logs why. A partial buy cancels the unfilled balance and manages the actual simulated shares.
- A sale uses the displayed bid size. The model deducts shares already consumed at an unchanged bid and size. An exit can remain pending until fresh liquidity appears. A stop or Exit all supersedes a pending trim. If the bid drops below the pending sell limit, the worker reevaluates the exit with a new delay. The trim must finish before breakeven and trailing start.
- **Shadow slippage** adds adverse cents per share on each side up to the order limit. Zero adds no extra cost beyond the spread, price movement during the delay and configured fees. Each separate partial sale is treated as its own simulated order for minimum fees.
- **Instant full fills** restores immediate full purchases at the ask and sales at the bid. It ignores simulated delay and slippage.

Decisions shows pending orders, misses and partial fills. Executions shows completed fills. Displayed size is a snapshot. This model cannot determine queue priority, hidden liquidity or actual routing latency.

## Independent trailing candles

**Exit → Trailing candles** applies in Shadow, Paper and Live when **Trail previous low after trim** is on. Same as entry preserves the existing behavior. Choose 5, 10, 15 or 30 seconds, 1 minute or 5 minutes to use a separate interval. For a five-second entry and one-minute trail, leave Entry candles at 5 seconds and choose 1 minute in Exit.

Only the previous completed trailing candle can raise the stop after the first sale finishes. The stop never moves down. Entry detection, initial stop, sizing, breakeven and the frequency of stop checks stay independent of this interval. A slower trail can give back more of a move.


## Checking settings during automation

Open Entry, Filters, Risk, Exit or Shadow to see the values used at Start, including the selected units. These pages stay read-only until automation ends. Return to Monitor for trade controls and logs.

## Chop filter

In **Automation → Filters**, choose a mode.

- **Off** preserves previous behavior and is the default.
- **After a loss** leaves the first trade unchanged. Following a losing automated trade during continuous monitoring, subsequent entries must pass the filter. A non-losing closed trade or a fresh Start clears this condition. All modes use net results. Paper and Live estimate unreported fees. With Stop after trade enabled there is no automatic re-entry to filter.
- **Always** checks every entry. Buy now also respects an active filter. The filter does not manage exits.

**Min upward efficiency** defaults to 30%. **Chop lookback** defaults to 12 entry-bar intervals. With five-second entries, that means 13 consecutive closes spanning one minute, ending at the completed peak before the pullback. Changing the trailing interval has no effect on this calculation.

Add up the absolute price changes between consecutive closes. Divide the net rise by that total and multiply by 100. A 6¢ rise with 20¢ of movement scores 30% and passes a 30% minimum. A steady rise scores 100%. A flat or falling run scores zero. This is a direction check, independent of the minimum run requirement.

The Decisions log shows “Choppy or falling run” with the score and threshold or “Chop filter warming up” when the peak lacks enough consecutive history. A normal pullback does not count against the prior run. The check is repeated on each new setup and does not impose a cooldown.

### Six-recording check

Median simulated net USD over 21 alternative event timings per recording. Entries use five-second bars and exits trail one-minute lows. The filter uses 30% over 12 changes. Other assumptions include $50 risk, 1% chase, 1.5% spread with the penny exception, 10% stop distance, 50% trim at 1R and 100 ms Shadow delay with displayed size. The PMAX replay ends before 09:30 ET and omitted size-only changes. The others use their full recorded windows. Each seed preserves the order of quotes and trades separately and assigns events to 20 ms buckets within each second. This tests timing sensitivity on six price paths.

| Recording | Off | After a loss | Always |
|---|---:|---:|---:|
| GNLN | 53.04 | 53.04 | 60.12 |
| NRSN | 81.40 | 81.40 | 81.40 |
| PMAX | 85.78 | 87.44 | 100.02 |
| SEAT | 138.79 | 187.57 | 187.57 |
| SVRE | 751.22 | 751.22 | 751.22 |
| TRUG | 587.76 | 587.76 | 57.85 |

On SEAT the first loss remained. The filter blocked the next two losses and one small winner. Median closed-trade drawdown fell from $110.12 to $36.11. At 250 ms delay, the same filter reduced median SEAT drawdown from $101.69 to $36.11. These recordings were used in development. Test fresh sessions before generalizing.

## Spread limits

In Filters, **Max spread (%)** measures the gap between ask and bid relative to the bid. **Always allow spread up to (c)** accepts gaps up to that many cents regardless of the percentage. Both limits are inclusive. The new setting defaults to 1 cent, including when loading a configuration without an auto.spreadCents entry. Set it to 0 to use only the percentage limit.

For example, with 0.8% and 1 cent, a $0.74 bid and $0.75 ask passes the spread check. A $0.76 ask at the same bid fails. A $5.00 bid and $5.03 ask passes because the gap is 0.6%. All other entry checks still apply. stonker checks the spread again before entry and logs the measured gap and enabled limits if it fails.

## Continuous monitoring

**Settings → General → Automation → Stop after trade** is Off by default. With Continuous shown in the monitor, one Start allows successive trades on the same ticker. Live confirmation covers the entire activation. Turn the setting On before Start for a single trade.

After an automatic exit, stonker waits for the position to be flat and orders and fills to agree. It keeps the current trade feed, candle history, indicators, P&L and daily losses. A new entry needs a fresh signal on a later candle. A nonzero watch timer restarts when the position closes and includes the cooldown. If it expires during the wait, monitoring stops.

### Re-entry cooldown

In **Automation → Entry → Re-entry cooldown**, set **After a loss (seconds)** (default 60) and **After a profit (seconds)** (default 0). Both accept whole seconds from 0 to 14400. Set both to zero to restore the previous behavior. Older INIs inherit these defaults under `auto.cooldownLoss` and `auto.cooldownWin`.

The Monitor counts down from the completed exit. Net breakeven skips the pause. Paper and Live use estimated fees until IBKR reports the commissions. A correction to the latest trade can change the wait, measured from the original close. The chop filter still applies independently.

During the wait, candles and indicators update. The controller discards breakouts and Automation buy requests, so a missed breakout needs a new setup. A new Start resets the timer. Stop after trade still ends monitoring.

To check it in Shadow, leave Stop after trade off and Watch timeout at zero. Following a net loss, check the Monitor for “Cooldown after loss” and the decision log for “cooldown 60s”. Confirm the countdown ends without a queued buy. A net win with the default settings should skip the countdown.

Stop buying suppresses further entries and cancels any remaining buy while managing filled shares. Exit all requests an exit and prevents another entry. Take over ends management. An unfilled entry, exhausted daily loss budget, session cutoff or unresolved alarm prevents automatic continuation. A partial sale does not restart monitoring.

## Changing the ticker

Click the ticker on Monitor for the 20 most recent symbols or start typing a letter to filter the same list as the main ticket. Inline completion follows the main preference. Use Up and Down to select, then Enter to load, or click a row. Enter loads the ticker in both windows and clears any manual ticket price. Esc, leaving the window or the configured idle timeout cancels an unfinished edit. Wait for the new ticker to load, then click **Start**. While automation is active only the monitor ticker stays fixed. Change the main ticker to view or trade another stock. Returning to the automated stock shares its existing quote feed. After automation ends the monitor follows the main ticket again. Shadow applies only to automation. Manual orders still go to the connected account.

## Reading the monitor

**Entry → Watch timeout (seconds, 0 off)** defaults to 0 in Shadow, Paper and Live. A positive value counts from Start until entry. It never closes a position. The previous default of 120 seconds migrates to 0, including if you deliberately chose 120. Other saved limits carry over. To restore two minutes, enter 120 and save.

With the timer off, stonker continues evaluating new setups until you stop it, it enters, or a session, data or account check stops it. History must still load within 20 seconds. The clock, trading halt and session checks remain active.

- **Waiting for pullback** counts completed entry bars with equal or lower highs after a peak. **Waiting for break** means the latest trade has yet to reach the trigger.
- **Entry paused** names the stale bid, ask or trade. The previous strategy decision stays visible. Fresh data resumes the checks automatically. A price update or a positive live size update at a known price refreshes only that side of the quote. Last trades and volume updates cannot refresh either side. The default age limit is 2,500 ms. Last trades also need a broker timestamp within the previous two seconds, allowing one second ahead.
- **Run too small** compares the peak with the lookback low. **Pullback too deep** measures the fraction of that rise given back, including the forming candle. **Stop too far** compares the limit-to-stop gap with the buy limit.
- **Preview** shows a possible trade, even when a filter blocks entry. **SIM BUY** and **SIM SELL** are simulated fills. **PAPER** or **LIVE** followed by **BUY sent** or **SELL sent** means an order was submitted. Check the order and position for fills.
- Scroll the decision log with the wheel or scrollbar. It keeps 500 entries across activations on the current connection. Scroll to the bottom to follow new rows. Hover over a clipped row for the full message when tooltips are enabled.

## Commission settings

Under **Risk**, Fee per share per side defaults to **0.5045 cents** ($0.005045). Minimum fee per order defaults to **$0**. Each buy or sale costs the larger of the minimum and shares times the rate. A 1,000-share buy followed by two 500-share sales costs $10.09 at the defaults. This estimate applies to existing INI files without these settings. Set both fields to zero to disable simulated fees and fee adjustments to planning. Reported broker fees remain visible.

All modes use this model before entering a trade. Fixed risk sizing reserves the entry and a single full exit plus the exit allowance. The first target includes the entry fee per share and the target sale fee per share, plus the chosen multiple of risk. One R includes the fill-to-initial-stop distance and round-trip fees. The breakeven stop covers estimated entry and exit costs for remaining shares and rounds up to a valid tick. A gap or execution below the stop can still produce a loss.

## Automation performance

The monitor tracks gross and net USD results for the current connection. Shadow, Paper and Live each have their own totals and execution history. Changing tickers or restarting monitoring preserves them. Disconnecting resets them. Manual orders are excluded.

- **Auto position** shows the shares under automation and their weighted average fill. **Open gross** marks the remaining shares at the bid. A stale bid or halt hides that value and the combined total.
- **Realized** includes partial sales at their fill price minus the average entry price. **Session gross** adds realized and unrealized results before fees. A trade counts once when it closes, including any scale-outs. A takeover ends tracking of the open quantity and leaves earlier realized results intact.
- **Executions** shows up to 500 fill updates for this mode. Each row lists local time, symbol, side, shares, price, realized P&L for that sale and remaining shares. A broker update can combine fills. The price is the incremental average derived from cumulative quantity and value. An order submission by itself adds no row.
- Switch to **Decisions** to review setups and rejections. Enlarge or maximize the window to see more rows. Each view keeps its own scroll position.

Shadow charges each simulated order, counts wins after fees and uses net losing trades for the daily cap. Paper and Live show actual IBKR fees on automation executions only. While waiting for fees the monitor shows Pending and leaves net values unavailable. The broker W/L display remains labeled Gross. The chop filter and daily loss ledger use net results. The main Orders panel includes manual and automated broker orders and excludes Shadow.

## Broker fee corrections

At close, Paper and Live use the reported USD fees for each completely covered order. An order with missing reports uses the configured rate or minimum on its total filled quantity. An unfilled order costs zero. Each separate exit order gets its own minimum. The close log uses estimated=1 if any estimate remains.

Later reports replace estimates. The ledger changes only by the difference between the old and new net loss for that trade. A correction to the latest close during continuous monitoring can change the chop filter. It invalidates any unsubmitted setup so the next trade must pass the checks again. Corrections to earlier closes can affect the loss budget but cannot replace the latest trade's chop state. Look for feeCorrection in the log. Corrections do not undo submitted orders.

Corrections are tracked in memory for the same broker account, connection and trading day, including after stopping monitoring. Starting Shadow, switching accounts, disconnecting or restarting ends this tracking. The risk file retains the last saved loss total including any remaining estimates. Earlier releases' gross totals are not reconstructed.

## Gross and net returns

The Monitor shows the current trade return while holding shares and the last completed trade return while flat. The final sale in Executions shows the return for the whole trade. Earlier sales show realized dollars for that sale.

Trade return divides realized P&L from all sales plus unrealized P&L at the current bid by the cost of all shares bought for the trade. Session return uses the same calculation across all automated trades in the current mode since connecting. It measures gross P&L per dollar bought, so reusing capital counts each purchase. Shares handed over to manual control leave the calculation at their original cost. Net return subtracts fees using the same purchase cost as denominator. Open net P&L also estimates one more order to liquidate the position. The fee column includes only fees already incurred. Missing data can make returns unavailable.

For example, buying 182 shares at $0.7393 and selling 91 each at $0.7690 and $0.8078 gives $8.9362 gross on $134.5526 of purchases, or +6.64%. Calculations use unrounded amounts.

## Cents and percent

Each setting has its own unit selector. Type 0.5 and select % for half a percent. Changing the selector keeps the number you typed. Existing settings stay in cents until changed. Save applies the changes across automation modes.

| Tab | Setting | Percentage reference | Shadow example |
|---|---|---|---|
| Entry | Entry buffer | Selected breakout level, minimum one tick | 0.25% |
| Entry | Max chase | Entry trigger | 0.50% |
| Risk | Below pullback low | Pullback low | 0.25% |
| Risk | Exit allowance | Initial stop when sizing, current bid when pricing each sell | 0.50% |

For a sub-dollar Shadow test, keep Fixed risk and the existing dollar and share caps while comparing these example settings. At $0.74, 0.50% equals $0.0037 before tick rounding. The percentage settings can allow more shares and tighter stops. They also change when an entry qualifies. The buy limit rounds down and the sell limit rounds up to keep the allowance within its bound. At a $1 or higher price, a sub-cent allowance may round to zero. Shadow timing and liquidity depend on the selected fill model.

## Reading stonker.log

Each successful activation writes all settings, units, route, mode and daily loss used. Each qualifying entry records the trigger, pullback low, limit, stop, available budget, exit allowance, per-share risk, individual share ceilings, chosen quantity and limiting constraints. A logged plan can still be blocked before submission. Confirm fills using SIM BUY or SIM SELL in Shadow, or fill records with order IDs for broker orders.

Position updates include the average cost and first target. Stop adjustments, the first condition triggering a full exit, sale attempts and final gross results are logged separately. A provisional average may use an order limit pending confirmation. Detailed calculations go to the file so the decision list stays readable.

## Signal rules

One activation watches one ticker and manages one position at a time. To watch a larger pullback try 1-minute bars, 600 seconds of run lookback, 2 to 8 pullback bars and a 1,200 second watch. Defaults are experimental.

- Candle choices are 5, 10, 15, 30, 60 and 300 seconds. A pullback consists of consecutive completed bars with non-increasing highs after the peak. The run is measured from the lowest low within the lookback up to and including the peak bar. Retracement includes the forming reversal bar. Gaps through the pullback invalidate the signal.
- A fresh Last print must cross the selected high plus the entry buffer, at least one tick. The choices are previous bar, latest red pullback bar, highest pullback bar and HOD before the reversal bar. The order limit includes the maximum chase above the trigger. A blocked break is skipped for that candle. **Buy now** waives only the crossing requirement. It still needs a valid pullback, filters, fresh quotes and risk checks.
- HOD and VWAP start at 04:00 New York time. VWAP uses historical WAP weighted by volume, falling back to close if unavailable, then real-time trade prices. EMA 9 and MACD 12/26/9 update on completed one-minute bars when the next minute trades. MACD filters require at least 35 completed observations. The reversal volume filter compares the forming bar with the prior whole bar.
- stonker asks for two days of minute bars and one hour of five-second bars at activation, then builds candles locally. The newest partial historical bar, differences between historical and streaming trade filters, missing prints and volume units can cause differences from a chart. stonker uses the IBKR clock for session boundaries, daily risk tracking and Last trade freshness. The monitor displays the last measured IBKR minus PC offset. If no valid time sample is available, wait for sync and click **Start** again. A stale clock stops waiting for new entries after five minutes. Open trades continue using the last synchronized clock advanced by elapsed time. Repeated starts on the same contract are paced by 16 seconds.

## Orders and recovery

All automated orders are ordinary outside-hours DAY limits. No stop, stop-limit, bracket or trailing order is submitted to IBKR. The initial stop is the pullback low minus its buffer. A live bid or eligible trade at or below the stop latches the exit. stonker prices a sell from the fresh bid minus the exit allowance. A sell limit can remain unfilled. The allowance is per order and further attempts use the new bid.

Position size is bounded by share cap, dollar cap and dollar risk. Fixed risk selects the largest size that fits both budgets including the limit-to-stop distance, exit allowance and estimated fees. Fixed shares and fixed dollars use the corresponding cap as the requested size and skip if the risk budget would be exceeded. The daily cap excludes manual trades. It counts losses after simulated or broker fees. Gains do not replenish it. Actual losses can exceed these estimates.

**Automation → Exit → Profit floor** works in Shadow, Paper, Live and Scanner Shadow. Save before starting. **Activate at (R, 0 off)** defaults to 0, which preserves existing exits. **Trail by (R)** defaults to 1.5. These settings are independent of **First target (R)** and **Sell at target (%)**.

The controller tracks the highest fresh bid during position management. Once that bid reaches estimated breakeven plus the activation multiple of initial risk, the floor follows the peak bid at the selected distance in R. It rounds up to the price tick, protects at least estimated breakeven and never lowers a tighter stop. It can trigger before the first target or continue after a partial sale. With activation at 2.5R and distance 1.5R, the stop rises to approximately +1R at activation and +2.5R at a peak of +4R. The floor does not sell shares when activated. A bid or eligible trade at or below the stop triggers the normal local exit. The stop price is not a guaranteed fill.

Check the log for `stopChanged reason=profit-floor`, `profit-floor-stop-bid` or `profit-floor-stop-trade`. INI keys are `auto.floorStart` and `auto.floorGap`. For offline replay use `--variant floor:floorStart=2.5,floorGap=1.5,target=3,trim=25`.

The first target uses the fee-adjusted risk described above. The target sale rounds down to whole shares with a minimum of one. After that quantity fills the stop can rise to breakeven and trail the previous completed low from the selected trailing interval. Optional time, MACD cross and no-progress exits operate on the remainder. Progress is measured by the highest observed bid relative to entry after estimated fees. stonker starts a session exit at **19:59:45 ET**. The clock gate has no holiday or early-close calendar and does not guarantee a flat account.

- Entry timeout requests cancellation once. No blind entry retry. stonker reconciles cumulative fills, terminal status and account position before a replacement exit. A cancel notice alone does not prove cancellation. If a stop triggers during an unfinished buy or trim, stonker waits for cancellation and reconciliation. Protection can be delayed during that wait.
- A trim or full exit has up to four submissions per phase. Replacement requires a terminal prior order and matched shares. Rejected exits, missing cancellation confirmations and mismatches need review in TWS. Other orders in the same stock can block management. Avoid changing the position in another client during automation.
- F5 controls manual actions. On the automated ticker, manual Buy and Sell are blocked, a manual Exit requests managed exit, and cancel shortcuts stop buying. Use the automation window for control. Take over before manually cancelling a working exit. Manual shortcuts can resume after automation finishes if F5 is still armed.
- **If stonker stops, the connection drops or quotes go stale, local protection can stop.** Check TWS immediately. Reconcile positions and all working orders. stonker does not reconnect and resume a trade automatically. An alarm may be accompanied by a sound and taskbar flash. A stale bid or halt can suspend a triggered sell until the feed recovers.
- Keep stonker.ini and stonker-ACCOUNT.risk beside the executable in a writable directory. Before submission stonker reserves planned risk. A pending reservation blocks further broker automation on this account after a crash or takeover. After verifying the account in TWS, start again with a flat symbol and use **Acknowledge** on the unresolved-trade message. The reservation remains charged for the day. Actual manual recovery P&L is not imported. Shadow accounting is in memory.

## Verification and extension

Run tests/run.cmd with Zig 0.14.1. The automation tests include repeated historical bars, time aggregation, delayed and duplicate callbacks, partial cancellations, late fills, missing confirmations, rejected orders, stale feeds, shadow execution, target and stop management and risk file recovery. Test the full broker flow in Paper with a one-share cap, including loss of connectivity, before relying on it. Compare the monitor to a chart with matching session and candle settings.

The strategy consumes time-stamped Bar values and explicit book inputs. Controller handles protocol events, time, account reconciliation and execution. The [offline replay tool](../tools/replay/README.md) feeds historical exports to Controller with a simulated clock and an in-memory transport.

See [feature ideas and replay findings](IDEAS.md) for proposed changes, previous experiments and follow-up tests.
