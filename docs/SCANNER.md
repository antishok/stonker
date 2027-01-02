# Scanner · 0.17.1 preview

## Trade on the connected account

**Trade** starts off. With Trade off, Shadow off means monitoring only, plus recording if selected. Turning Shadow off never enables broker orders.

1. Connect to Paper or Live. Set the route and save the desired Automation settings. Check **Stop after trade** if you want entries to switch off after the first order attempt.
2. Select **Trade**, **Record** and **Shadow** independently before starting. Trade alone sends Pullback orders without running simulations or creating a recording folder. Shadow adds Pullback, Squeeze and premarket Combined. Record saves the session. Click **Start trading** and review the account, route and risk settings. The saved standalone Automation execution mode has no effect on Scanner.
3. Scanner sends only primary Pullback signals. **Automation** handles the broker order and exits. Use Automation and the main order list for broker fills. Scanner trade history and totals show simulations. Squeeze, Combined and the comparison trials never send orders.

The broker evaluates Pullback on the same market feed with its own entry state. Simulated fills, cooldowns and simulated loss limits do not block broker signals. The broker checks actual positions, open orders, account risk remaining, cooldown, route and live book. It skips signals while busy and never queues them. Broker trading and standalone Automation share one manager. Manual trading on other symbols remains available.

**Skip** cancels an outstanding buy on that ticker. **Stop** and **Stop ET** stop new entries and monitoring. Automation keeps managing an open broker position while connected, even after recording ends. A disconnect ends the trading session and local stops. Check outstanding orders and positions in TWS. Starting again requires another explicit Trade selection. Closing only the Scanner window leaves it running.

While recording, compare broker.decision, broker.audit and broker.skip in scanner.tsv with order events in actions.tsv. A stop can end the recording before the last broker exit. Check Automation and the broker order history for any remaining fills.

## Skip a ticker

Click the **Skip** box at the right of a **Top Gainers** row. The check follows the symbol through rank changes, disappearance and reappearance. You can check it in preview before **Start monitoring** or while monitoring. Click again to restore normal eligibility. A new HOD alert cannot override a skip.

Scanner cancels pending simulated buys and prevents new entries for that ticker across all strategies and trials. An existing simulated position keeps its feed for exits during normal rotation. Skipping never forces a sale. Once flat, the slot becomes available to another candidate. Main-window orders and standalone Automation are unaffected.

Closing the window preserves skips. **Stop**, a scheduled stop or an app restart clears them. Recorded changes appear as **veto** events with **on** or **off** in scanner.tsv. While skipped, candidate rows show **Skipped**.

## Restricted symbols

During monitoring, stonker checks the account eligibility reasons in the existing IBKR stock lookup. A restricted match skips the quote and trade subscriptions and yields its slot to the next eligible candidate. Hover over **Top Gainers → Selection** for all reported reasons. A recording includes a `restricted` event in `scanner.tsv`. This applies even with Shadow off. Preview alone does not request contract details. Stop and restart monitoring to refresh exclusions. Reconnecting also refreshes them.

Open **Scanner** at the bottom right of the main window. Preview works without a broker connection. Update stonker first, then use private Firefox extension 0.4.5 for the full initial HOD table. The existing native bridge works unchanged. Older 0.3 snapshots only populate Top Gainers.

## Connect

1. Extract the Windows build into a writable folder. For a separate test installation, copy your existing stonker.ini beside stonker.exe.
2. Run tools/scanner/install.cmd once from its permanent location. This registers the local Firefox helper for the current Windows user. Run it again if you change the installation folder. Use uninstall.cmd to remove the registration.
3. Remove the old temporary add-on. Open about:debugging in Firefox, select **This Firefox → Load Temporary Add-on**, select the new extension ZIP and refresh the dashboard. Keep one dashboard open with both scanner panels visible. The extension icon appears in the address bar on the dashboard. Temporary installations last until Firefox exits.
4. Check **Firefox connected** and compare both tables. The popup bridge status confirms delivery to the helper. The Scanner window confirms receipt in stonker.

The bridge uses Windows session-local shared memory. Other processes in the session can provide input. No page URLs, credentials, account identifiers or order instructions cross it. The public repo contains the Windows side only.

## How selection works

High of Day Momentum holds the latest 12 alerts. Resize or maximize Scanner to see more rows. Scroll with the right-hand scrollbar, or use the mouse wheel over the HOD header or rows. Hover over a filter label or input for help using the usual tooltip delay. The time is Eastern. Rank is captured when the extension observes the row, including names outside the top ten. A dash means the symbol was absent from the available ranking. Initial rows are labeled History. When a new row arrives more than five seconds behind the PC clock or more than two seconds ahead, it is marked late and ignored for priority. Keep Windows time synchronized.

**HOD decision** describes an individual event. History means the row was present at initialization. Late means the time check failed. Expired means the priority window ended. A timely alert uses the latest Top Gainers values for selection. Those can differ from the values on the original HOD row. A priority alert still needs an available subscription slot and a valid strategy signal to trigger a simulated trade.

**Selection** shows current monitoring eligibility and the first failed condition, including the threshold. For example, Daily RVOL 2.01 < 5 means the Daily Rate column was below the configured minimum. Five-minute relative volume is a different metric. Ranking, eligibility and simulated trade execution are separate.

Top Gainers shows current metrics for the top ten. A candidate must currently pass all filters. The defaults are top five, price $2–20, float up to 10 million shares, daily RVOL at least 5 and gain from close at least 10%. Unknown float or daily RVOL fails. **News 0/1** defaults to 0. Set 1 to require a visible flame of any age. A flame alone does not establish a catalyst.

Pending buys and open positions in Pullback, Squeeze and Combined keep their slots during normal rotation. **Managing trade** identifies these tickers. A manual position or standalone Automation still takes precedence. For remaining slots, the newest timely HOD observations take priority, with gainers rank breaking ties. The extension keeps the newest accepted time per ticker, even if it joins the top ten later. With three slots, a qualifying rank-four alert can replace a warm-up ticker ranked third. The remaining slots favor recent turnover, then gainers rank. **Waiting for HOD** means the stock qualifies for advance monitoring while waiting for a timely alert. A dash under **Last HOD** means the extension has no eligible alert timestamp for this symbol. Alerts are informational until the normal strategy independently generates a signal.

**HOD sec** sets priority and Pullback entry eligibility for 60 seconds by default. A new alert refreshes the window. The original observation time survives subscription setup. Starting monitoring within that window can use the remaining time. Recent history can activate the window. For example, set **HOD sec** to **300** to allow two more minutes after loading a three-minute-old alert. The clock on an initial alert is treated as today in US Eastern time. A future initial time is ignored. Reloading the page or starting Scanner again does not give an old event a new five minutes. Extension 0.4.5 checks all loaded HOD rows, while stonker with 0.4.4 can use the initial history it receives in the 12-row display. Newly arriving late rows remain excluded. Set 0 to remove the Pullback entry gate while retaining 60 seconds of selection priority.

### Light watch and full feeds

**Light watch** in Top Gainers means the stock qualifies but has no full IBKR slot. Scanner tracks the dashboard price and cumulative volume without subscribing to additional quotes or trades. These samples only affect selection. They cannot trigger entries, simulate fills or replace missing prints. Promotion starts a full subscription and warm-up. Squeeze needs at least ten seconds of observation and may miss a fast breakout.

Among eligible stocks without fresh HOD priority, Scanner estimates turnover from the increase in displayed shares over roughly 30 seconds multiplied by the latest price. It fills slots first from stocks at $500,000 or more, then $100,000 or more, then the rest. Higher gainer rank wins within each group. The estimate can be coarse because the dashboard rounds volume. Missing or decreasing volume, a lost ranking or a stale dashboard resets the estimate. Before enough observations arrive the ticker keeps ordinary rank priority within the lowest group. The candidate log includes turnoverBand (-1 unavailable, 0 low or warming, 1 middle, 2 high).

### Volume and ticker priority

**Min Vol M** uses the cumulative share volume displayed in Top Gainers. For example, 15 requires at least 15 million shares traded so far today. Fractional millions are supported. The default 0 disables the filter. Volume can be rounded by the dashboard. A positive threshold rejects missing values, including older extension messages. **Vol M** displays the value used. Daily RVOL remains a separate test.

Active standalone Automation or a nonzero US stock position reserves the ticker. Arming the main window and submitting an unfilled order both leave Scanner monitoring in place. Even a partial fill reserves the ticker once the broker reports a position. Scanner releases that feed and can admit the next qualifying stock. Any open scanner simulation for a reserved symbol ends unfinished with no invented fill. Normal selection resumes after the reservation clears. This does not reserve an extra broker subscription for another ticker.

## Monitor, record and simulate with Trade off

Choose **Record** and **Shadow** independently before pressing **Start monitoring**. Both are initially off. Stop to change the filters or switches. The choices save on start.

| Record | Shadow | Result |
|---|---|---|
| Off | Off | Monitor IBKR feeds only |
| On | Off | Monitor and save recordings |
| Off | On | Monitor and simulate without a recording folder |
| On | On | Monitor, simulate and save recordings with decisions |

**Max feeds** sets how many symbols Scanner monitors at once (1–10, default 4). With **Top N** at 7 and **Max feeds** at 4, the first seven ranks compete for four slots. The first upgrade from a saved five shows four. Start monitoring to save it or enter another limit first. Stop monitoring to change the limit, then start again. When four stocks qualify, all four can stay monitored after a priority window expires.

IBKR limits simultaneous tick-by-tick subscriptions. A 100-line allowance supports five such streams across clients. Four full scanner feeds leave one for standalone Automation if no other client uses it. Ordinary main ticket quotes use regular streaming. Scanner feed warnings stay visible in the app without flashing the main taskbar icon.

The manual recorder retains its three-symbol limit. Stop manual recording before starting Scanner. Hiding Scanner keeps it running. **Stop** ends monitoring and any simulations, including unfinished ones. Main-ticket Automation remains separate. Choosing Disconnect ends monitoring. Browser data older than four seconds freezes selection and pauses new Shadow entries while existing feeds and simulated exits continue. Browser heartbeat alone cannot verify upstream data freshness.

Pullback loads saved Automation settings at start and forces simulation on a local engine for each symbol. It requires live quotes, fresh trades, broker time and warm history. With Trade off, simulations cannot send orders. Manual orders and separately started Automation retain their own execution settings. Each ticker has its own loss budget and cooldown. **Waiting for HOD** replaces the previous setup message when the HOD window closes. The feed and candles still update. A countdown shows how long new entries are allowed. Open simulations continue to manage exits.

### Scanner trade history

The bottom panel shows Pullback counts and results by ticker. A Squeeze position appears at the front of the ticker state while open. Separate session totals include closed trades across all symbols, even those no longer monitored. An asterisk means a simulation ended unfinished. Open and unfinished trades do not count toward closed P&L. A returning ticker keeps its closed results, loss budget and cooldown and warms up its indicators again.

Click **Trade history** next to High of Day Momentum to view closed trades in the upper table, newest first. Buy and sell times are Eastern. Sell time is the final exit and average sale price includes partial exits. Use the scrollbar or wheel over that table. Click **HOD alerts** to return. History works with Record off, survives Stop and resets at the next Start monitoring or app restart. Enable Record for a permanent scanner.tsv log.

**Stop ET** is blank by default. Enter a 24-hour Eastern time such as 9:30 or 09:30. The next occurrence after Start is used, including tomorrow if that time has passed. The PC clock determines the cutoff using US daylight saving rules. This is a one-time stop. It applies while the dashboard is offline or broker retries are pending. It closes the scanner recording and ends scanner simulations just like Stop. It leaves standalone Automation, broker positions and orders alone.

## Starting before the dashboard comes online

Connect stonker to TWS or Gateway, set **Record** and **Shadow**, then click **Start monitoring**. With Record on, the folder opens immediately. **Waiting for dashboard / monitoring active** means the scanner is running with no fresh rows yet. Keep the PC awake and leave Firefox and the dashboard open. Selection begins when fresh scanner data arrives. A Firefox bridge connection alone is insufficient.

If the broker connection drops unexpectedly while Scanner runs on its own with Trade off, stonker closes the old segment and retries the same API port, mode and account every 30 seconds. TWS or Gateway must be running and logged in. A login prompt can require user action. Once broker sync completes, Record starts another folder. Keep all segments for analysis. Missing intervals are not backfilled.

Shadow carries forward per-symbol losses and cooldowns. Open simulations at disconnect are unfinished. New subscriptions warm up again. Scanner recovery does not re-arm the ticket or restart separate Automation. Active standalone Automation at disconnect or a mismatched account prevents scanner recovery. **Stop**, manual **Disconnect** or quitting ends the run and cancels future retries.

## Verify

Compare HOD times and strategies against the browser, including historical rows. Start monitoring with both switches off and confirm no session folder appears. Change the ticket and confirm the scanner stays on its own feeds. Stop, enable both switches and start again. Watch for a qualifying HOD alert and confirm the selected feed shows the remaining HOD time. Close the dashboard to check stale handling.

With Record on, starting monitoring creates one folder even if all stocks fail the filters. **No matches** means the scanner is recording its observations but no ticker currently qualifies for market data. The same folder stays open across empty intervals. Stop and start again to create a separate folder.

**Open folder** opens the session under Recordings beside stonker.exe. Check session.txt for scanner=1 and symbols_at_us, market.tsv for feed data and scanner.tsv for selected metrics, HOD observation milliseconds, decisions and simulated fills. In scanner.tsv, filters records settings, candidate records current top-N metrics, and hod compares each observed alert with its gainers row. Missing float or RVOL is encoded as -1. The selection event lists the ranks and the first filter each stock failed when the selection changes during recording. Do not count unfinished simulations as closed trades.

## Local protocol

The helper accepts a length-prefixed Firefox native message containing an ASCII JSON string. S2 sends UTC epoch milliseconds and 1–10 gainers in descending gain order. Each row contains symbol, price, float shares, daily relative volume, gain percent, news flag and HOD receipt milliseconds or 0. A count of 0–12 alert rows follows. Each contains the first six market fields, observation rank, Eastern seconds since midnight, kind (history, fresh or late), receipt milliseconds and hexadecimal ASCII strategy text. S1 omits the alert list. The receiver rejects malformed, oversized and stale frames. See src/scanner/feed.hpp.


## Compare Shadow strategies

Turn **Shadow** on and click **Start monitoring**. Pullback and Squeeze use the same selected feeds. They simulate independent positions, so both can trade the same ticker. Open **Trade history** for separate counts and net results, with the strategy on every row. Click **HOD alerts** to return. Neither strategy sends orders. There is no new setup step or subscription.

- **Pullback** keeps the existing Automation rules, including the scanner's HOD timer.
- **Squeeze** runs on eligible premarket feeds from 04:00 until 09:30 ET. It can enter during pre-HOD watch using its own breakout. The top-N, price, float, volume, RVOL, gain and news settings still apply. The time limit blocks new entries, including pending buys. Existing positions continue under the exit rules while their feeds remain available.
- Squeeze keeps its feed while a buy is pending or a position is open. Losing a feed, disconnecting or stopping while holding marks that simulation unfinished. Unfinished results stay out of closed net. A returning feed starts fresh price history. The attempt count and one-fill limit persist until Scanner starts a new session.
- Both use the saved risk budget, share and value caps, fee assumptions, Shadow fill settings and exits. Squeeze always sizes by risk, with a 3% stop from the signal and a 1% chase cap. The loss budgets are separate. The comparison assumes each strategy can use the displayed liquidity independently.

After ten seconds of observation, Squeeze requires a 2% rise over five seconds and at least ten trades worth $100,000 combined in two seconds. A print of at least 100 shares must break the previous 30-second high by a cent, excluding the last second from that reference. Bid must support the level, spread must be at most **one cent and 1% of the bid**, the latest trade must be within 0.5% of the rolling high and within 2% of the high seen since attachment. The experimental price range is $0.90 to $20. Up to three attempts are spaced at least 30 seconds apart. One fill, including a partial, ends buying for that ticker.

Starting in 0.16.8 the same spread check applies to standalone Squeeze and to Squeeze within Combined. A $2.05 bid and $2.07 ask fail even though the spread is below 1%. A $0.97 bid and $0.98 ask fail the percentage check. A rejected print consumes no buy attempt. Tightening the quote later requires a new confirming print. Pullback keeps its own spread settings. Pending orders and exits use the existing rules. The signal spread does not guarantee a fill price.

With **Record** and **Shadow** enabled, check the `signal flags=` rows in `squeeze.audit` and `combined.squeeze.audit`. The new `spreadCents` field reports the spread at the signal. One cent appears as `1.0000`.

With **Record** on, filter scanner.tsv by events starting with `squeeze.`. The audit rows include signals, missed fills, stops and closed results. A signal skips if at least two warnings are present. The flags value sums 1 for fading above-midpoint buying, 2 for weak or unconfirmed bid support, 4 for accelerating turnover with weak price progress, 8 for shrinking advances between peaks and 16 for repeated momentum legs. A zero-quantity plan or a moved book can also produce a skip.

### Combined comparison in 0.16.4

Enable **Shadow** and click **Start monitoring**. Record is optional as of 0.17.1. Combined uses the same premarket feeds as standalone Pullback and Squeeze. It adds no subscriptions or orders. In 0.16.5 the status strip shows three separate net results after fees. **Trade history** shows closed counts and labels each Combined trade **Combined / Pullback** or **Combined / Squeeze** according to its owner. An asterisk flags unfinished positions, with the count shown in the history header. Only closed trades contribute to net. Compare the three results separately. Adding them would double-count overlapping trades. Per-ticker results still follow Pullback.

Each ticker starts with both strategies eligible under their own rules. A pending simulated buy reserves the ticker while it resolves. Pullback gets priority on a simultaneous signal. A missed or cancelled order releases the reservation. Only the first positive fill, including a partial fill, chooses the owner. The other strategy sits out that ticker for the rest of the monitoring session.

- Pullback can trade again under its normal rules, including cooldown and loss limits.
- Squeeze keeps its one-fill limit. Its three entry attempts and 30-second retry spacing carry across feed changes.
- Combined stops taking entries at 09:30 ET and manages existing positions while data is available. It keeps a feed for a pending buy or open position. A manual takeover or disconnect preserves ownership and marks an interrupted open position unfinished. Combined skips that ticker for the rest of this session after an unfinished trade.
- Stopping and starting monitoring creates a new session. An automatic reconnect continues the current one.

In `scanner.tsv`, look for `combined.owner` and the strategy name. For closed results, filter `combined.pullback.audit` and `combined.squeeze.audit` for messages beginning with `closed ` and use `netUSD`. Keep Combined separate from standalone results. The same move can appear in more than one simulation.

### Pullback comparisons in 0.16.2

Enable **Record** and **Shadow** together before starting the scanner. Seven extra Pullback simulations share each selected premarket feed. Your regular Pullback remains the control. Squeeze continues separately. No new feeds, controls or orders are required.

In the recording folder, filter the event column of `scanner.tsv` by `pb.`. Each name ends in `.audit` or `.decision` for strategy events. Look for `filter pass` and `filter skip` for estimated buying, `SIM BUY` and `SIM SELL` for fills, and `closed` with `netUSD` for realized results after fees. Keep results separate by variant. The alternatives can trade the same liquidity.

| Prefix | Additional entry condition |
| --- | --- |
| `pb.0.early.` | Current Pullback entry |
| `pb.10000.` | At least 10,000 estimated buyer shares in one second |
| `pb.17500.` | At least 17,500 estimated buyer shares and 60% buying pressure in two seconds |
| `pb.25000.` | At least 25,000 estimated buyer shares and 60% buying pressure in two seconds |

Each volume filter runs with `standard` and `early` exits. A print above the prevailing midpoint counts as estimated buying when both quotes are at most 2.5 seconds old. Pressure is that buying as a fraction of eligible trade dollars. Windows use receipt time and include the breakout print.

The early exit checks from two seconds up to, but excluding, three seconds after the first fill. It exits on `failed-breakout` when the bid is down at least 0.25R from average fill, the best bid since entry stayed below +0.25R, and estimated buying is at most 35% of at least $1,000 traded in the last second. Existing stops still apply.

Trials inherit the scanner’s Pullback eligibility and fill settings. Each keeps its own per-symbol losses and cooldown across feed changes in a monitoring session. Entries stop at 09:30 ET. Existing positions can exit while the feed remains available. Trials cannot retain a scanner slot. A removal, disconnect or stop can leave an `unfinished` position or a `cancelled` pending buy. Exclude those events from closed trade counts. These extra Pullback trials stay out of Trade history and the displayed totals.

### Shared data and replay timing in 0.16.3

Record + Shadow automatically saves [scanner replay timing](RECORDING.md#scanner-replay-timing-since-0163) in `dispatch.tsv`. Keep it with the rest of the session. No additional setting is needed. The simulations share decoded Last prints and quote snapshots. Pullback trials share one rolling calculation per buying window per ticker. Each controller retains its own entry decisions, stops, positions, simulated liquidity usage, fees and cooldowns.
