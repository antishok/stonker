# Changelog

## Changes in 0.17.1 (scanner branch preview)

- Select Trade, Shadow and Record independently. Broker Pullback uses its own signal state and shares the market feed. Shadow includes premarket Combined even with Record off.

## Changes in 0.17.0 (scanner branch preview)

- Add Scanner Trade for Pullback on the connected Paper or Live account, with automatic Record and all three Shadow comparisons. The switch starts off and never rearms on reconnect. Automation manages one broker trade at a time and continues exits after Scanner stops.

## Changes in 0.16.8 (scanner branch preview)

- Require a spread of at most one cent and at most 1% at the Squeeze signal, both standalone and within Combined. Record the signal spread in cents. Pullback, pending fills and exit rules are unchanged.

## Changes in 0.16.7 (scanner branch preview)

- Add a one-click Skip box to Top Gainers. Block new Scanner entries per symbol for the session, preserve open exits and record changes in scanner.tsv.

## Changes in 0.16.6 (scanner branch preview)

- Use Top Gainers for Light watch. Prioritize recent dollar volume among eligible tickers without fresh HOD alerts. Keep full feeds for pending buys and open positions in Pullback, Squeeze and Combined.
- Default Max feeds to four. A saved five becomes four on upgrade. Choose five again before starting if desired.

## Changes in 0.16.5 (scanner branch preview)

- Show Combined net alongside Pullback and Squeeze in Scanner Record + Shadow. Trade history identifies the owning strategy and separates closed results from unfinished positions. Pullback remains primary.

## Changes in 0.16.4 (scanner branch preview)

- Add a premarket Combined comparison to Scanner Record + Shadow. The first simulated fill gives that strategy the ticker for this monitoring session. Track ownership and results under `combined.` in scanner.tsv, independently of the existing strategies and Trade history.

## Changes in 0.16.3 (scanner branch preview)

- Record scanner inputs, worker steps, broker time and strategy eligibility in dispatch.tsv for replay. Existing recording columns stay unchanged.
- Share decoded Last prints, quote snapshots and rolling buying volume across scanner simulations. Preserve independent strategy state.

## Changes in 0.16.2 (scanner branch preview)

- Run seven independent premarket Pullback simulations during Record + Shadow, sharing existing feeds. Log buying filters, early exits, fills, net results and interruptions under `pb.` in scanner.tsv. Keep experimental trades out of scanner totals and feed selection.

## Changes in 0.16.1 (scanner branch preview)

- Display IBKR account restrictions on the main ticket and block opening buys and additions. Closing orders and short covers remain available.
- Exclude restricted symbols during scanner qualification and move to the next candidate. Show the reason in Selection and record the broker message.
- Refuse restricted entries in standalone automation, including Shadow, while preserving position management.

## Changes in 0.16.0 (scanner branch preview)

- Run a premarket Squeeze simulation beside Pullback on the same Scanner Shadow feeds. Track independent fills, exits, net results and unfinished positions.
- Show both totals and the strategy on each row in Trade history. Record comparison events with a `squeeze.` prefix.

## Changes in 0.15.9 (scanner branch preview)

- Add an optional profit floor in Automation → Exit for Shadow, Paper, Live and Scanner Shadow. It raises the local stop from the highest fresh bid, even before the first target sale. Existing settings leave it off.
- Record profit-floor stop changes and exit reasons. Offline replay accepts the same settings.

## Changes in 0.15.8 (scanner branch preview)

- Show time left for HOD entries and hide stale setup messages when entries are blocked.
- Count recent initial HOD rows using the alert time. Extension 0.4.5 covers the full loaded table.
- Add closed Shadow trade history, session totals and per-symbol results through feed changes and Stop.

## Changes in 0.15.7 (scanner branch preview)

- Add an optional minimum individual breakout print under Automation → Entry. Applies across execution modes and Scanner Shadow. Existing settings default to zero (off).
- Support minPrint in replay and preserve older INIs.

## Changes in 0.15.6 (scanner branch preview)

- Keep monitoring an armed main ticker and unfilled orders. Reserve stocks only for open positions and active standalone Automation.
- Move Min Vol M beside Min RVOL. Give the former help line to HOD rows and show input errors in the existing status area.

## Changes in 0.15.5 (scanner branch preview)

- Give standalone Automation, armed main tickets, working orders and held stocks priority over Scanner. Show the reason for exclusion.
- Add Min Vol M, Top Gainers volume, and volume logging with Firefox extension 0.4.4. Older snapshots remain usable with the filter disabled.
- Add optional Stop ET for a one-time Eastern-time cutoff, including unattended and reconnecting sessions.

## Changes in 0.15.4 (scanner branch preview)

- Allow Start monitoring with IBKR ready while the dashboard is offline. Pick up qualifying stocks as fresh data arrives.
- Retry interrupted scanner connections every 30 seconds on the original account and port. Save separate recording segments and preserve Shadow loss totals and cooldowns. Stop and manual disconnect cancel retries.

## Changes in 0.15.3 (scanner branch preview)

- Set Scanner **Max feeds** independently of Top N. Monitor, record and simulate 1–10 symbols at once, default 5. Keep manual recording at three.
- Show scanner feed warnings in the app without flashing the main taskbar icon. Keep manual recorder and separate Automation alerts unchanged.

## Changes in 0.15.2 (scanner branch preview)

- Record keeps one scanner session open through empty watchlists. Log filter settings, candidate metrics and HOD observations even while waiting.
- Show numeric rejection thresholds. HOD now displays float and explains how current gainers data affects the decision. Gain follows ticker in Top Gainers.

## Changes in 0.15.1 (scanner branch preview)

- Scanner resizes and maximizes. The HOD table has its own scrollbar and responds to the wheel only over the table.
- Filter labels and inputs have tooltips. Pre-HOD watch distinguishes warm-up from HOD priority.
- The scanner recording now includes ranking and selection reasons on change. The selection rules are unchanged.

## Changes in 0.15.0 (scanner branch preview)

- Open **Scanner** from the main window. Firefox extension 0.4 supplies High of Day Momentum alerts separately from Top Gainers.
- Fresh qualifying alerts take priority over idle warm-up symbols. Open simulated positions keep their feeds. Set Record and Shadow independently before starting monitoring.
- Removed Copy quote info and the duplicate spread. Compact layouts keep spread in the status line.
- See [scanner setup](docs/SCANNER.md).

## Changes in 0.14.21 (scanner branch preview)

- Market recorder → Scanner previews ranked candidates, explains filter failures and automatically follows up to three qualifying tickers.
- Record independently or enable simultaneous Shadow simulations. Scanner decisions are saved in scanner.tsv. See [setup and controls](docs/SCANNER.md).

## Changes in 0.14.20

Automation → Risk → Stops and loss limits adds **Max stop / run (%, 0 off)**. Set it to 40 to skip entries whose planned stop distance exceeds 40% of the preceding price rise. Existing INIs default to off.

## market-recorder 1.3

The historical scanner now records through the end of premarket by default. Reopened scans use the current end setting. Uncheck **Record until 09:30 ET** for fixed windows. Earlier recordings remain intact.

## Changes in 0.14.19

Historical downloads now show progress on the Windows taskbar. Find **Skip size-only quotes** in **Settings → General → Automation & recording**. It defaults to off. Save settings to keep your choice across restarts.

## Changes in 0.14.18

Automation → Entry → Re-entry cooldown adds separate waits after net losses (60 seconds) and profits (0 seconds). These defaults also apply to existing settings files. Set both to 0 for the previous behavior. Monitor shows the remaining wait. Blocked signals are discarded while indicators continue updating.

## Changes in 0.14.17

Historical downloads now log IBKR error codes and messages, empty tick replies and pages that start beyond the requested range. Failed downloads also log trade, quote and warm-up bar counts. Download and trading behavior is unchanged.

## Changes in 0.14.16

Every successful automation Start records the monitored ticker under Recordings, even if no entry occurs. See [recording details](docs/RECORDING.md). Switching the main ticket or starting a separate manual recording leaves that session intact. The Monitor ticker now shares the main ticket's recent-symbol dropdown, inline completion, mouse selection and keyboard navigation. Keep your existing stonker.ini.

## Changes in 0.14.15

Paper and Live now use net losses for the After a loss filter and daily risk budget. Each filled order uses the configured fee estimate until IBKR reports fees for all its filled shares. The controller recalculates losses on updated reports, including after Stop on the same connection. See AUTOMATION.md for settlement limits. Keep your existing stonker.ini.

Windows File Properties, the window title, startup log, diagnostics and automation activation log read the same executable version. To bump the build, edit the version components in resources/stonker.rc and run build.cmd. The tests run without the application resource.

## Changes in 0.14.14

Automation settings are grouped under headings. Choose Shadow → Execution to switch between simulation and the connected account. The same tab holds the simulated fill model, delay and slippage. Estimated fees still apply to every mode under Risk. Scroll each tab independently with the mouse wheel, scrollbar or Page Up and Page Down. Save and Discard apply across all settings tabs.

Keep the existing stonker.ini beside the executable. This release preserves setting keys, default values and trading behavior.

## Changes in 0.14.13

Automation → Filters adds an optional chop filter. Choose After a loss to check the direction of recent price movement before re-entering, or Always to check every setup. Off keeps existing behavior. See [automation details](docs/AUTOMATION.md) for examples and replay results. Keep your current stonker.ini.

## Changes in 0.14.12

Automation → Exit → Trailing candles controls the previous low used after taking profit. The default follows the entry interval. Automation → Shadow → Shadow fills now defaults to delayed, size-limited simulation with a 100 ms delay and zero extra slippage. The instant model remains available. See [automation details](docs/AUTOMATION.md).

Keep the existing stonker.ini beside the new executable. The update ships without a replacement settings file.

## Changes in 0.14.11

Orders shows IBKR fees per order and **Day fees** for all available USD stock executions on the connected account, including orders hidden by a history filter. Each execution ID counts once. A later fee update replaces the earlier amount. In compact rows the fee follows average fill. Three dots indicate missing reports and a + after the daily total indicates incomplete coverage. The total depends on execution history available from TWS. Non-USD fees are not converted.

Automation → Risk includes a fee estimate per side and an optional per-order minimum. All automation modes use estimates for sizing, targets and breakeven. Shadow uses simulated fees and Paper/Live use reported fees for net results. See [automation details](docs/AUTOMATION.md).

## Changes in 0.14.10

The log now keeps the full numeric precision of execution prices and order averages. It records IBKR commission and realized P&L reports, account and ticker P&L snapshots, and order rejection messages. Order entry and execution behavior are unchanged.

## Changes in 0.14.9

After reconnecting, stonker requests execution reports for the account to restore fill quantities and average prices for completed orders. Working orders stay at the top. Restored history shows the newest completion first, using execution time when completion time is missing. Order IDs break ties where available.

The figures can update as execution reports arrive. If IBKR omits an average from both the summary and the matching execution reports, stonker leaves it unavailable. Replayed history does not add trades to automation P&L.

## Changes in 0.14.8

Two-line order rows now fit details to the actual text width. Average fill comes first when available. Completed orders put the limit last and use the space otherwise reserved for Cancel.

## Changes in 0.14.7

While automation runs, open Entry, Filters, Risk or Exit to inspect the settings used at Start. Editing resumes when automation ends.

Filters now accepts a spread that meets either the existing percentage limit or a new cents limit. The cents limit defaults to 1 even for existing installations. Set it to 0 for percentage only. Rejections show the measured spread and both enabled limits.

## Changes in 0.14.6

The main ticker can change during automation. The Auto button shows the automated symbol when it differs. Quotes, orders, stops and P&L stay with the original symbol. Switching back reuses its feed.

## Changes in 0.14.5

**Settings → General → Automation → Stop after trade** defaults to Off. A single Start can now place multiple successive trades on the same ticker in Shadow, Paper or Live. The monitor shows Continuous or One trade. The setting takes effect at Start. Use Stop or Stop buying to prevent additional entries.

## Changes in 0.14.4

Automation tooltips now appear and disappear independently of the main ticket to prevent tab hover from raising the main window.

## Previous changes

Open **Record** and click the **Historical download** heading to fetch past trades and quotes from TWS or Gateway. Enter a ticker, trading date and completed interval in New York time. See [RECORDING.md](docs/RECORDING.md) for timing and replay limitations.

Click any of the three bindings at the top of **Settings → Hotkeys**, press a new combination, then save. Arm defaults to F5, Automation to F6 and Ticker to F1. These shortcuts work locally. Automation and Ticker also work in the automation monitor. Existing preset conflicts must be resolved before saving. Restore defaults resets the three bindings and the trading presets.

The recorder and automation windows now stack independently. Closing either hides it. Exiting stonker ends downloads and recordings.

## Ticker entry in 0.13.11

Start typing in the main window or Automation Monitor to replace the shared ticker. Press Enter to load it or Esc to cancel. While automation runs, edit the main ticker independently. The monitor follows the main ticker again when automation ends. Loading a ticker keeps the current arming state and clears any manual limit price.

## Automation in 0.13.10

The Monitor shows gross trade and session returns. Executions includes the full trade return on each closing sale. Entry and Risk now offer independent Cents and % selectors for the four price buffers. Existing values stay in cents. The automation log includes the settings, sizing calculation, fills, targets and exit reasons. See [Automation](docs/AUTOMATION.md) for examples.

## Earlier automation updates

The monitor now counts live bid and ask size updates toward quote freshness for the selected ticker. Each side has its own timer. The Last trade check is unchanged.

Enlarge the automation window to see more rows in Decisions or Executions. The monitor now tracks position, realized and unrealized P&L, total P&L and closed trade outcomes per mode across monitoring sessions on the current connection.

The watch timer defaults to off in every mode. Existing 120-second settings migrate to off. Set a positive timeout in Entry to enable it. Monitor separates feed pauses, trade previews and simulated fills, with 500 scrollable decisions. See [AUTOMATION.md](docs/AUTOMATION.md).

## Upgrading to 0.13.4

Close the previous app. Rename your existing settings file to `stonker.ini` and its section header to `[stonker]`. Rename each account risk file to `stonker-ACCOUNT.risk`, keeping the existing account ID and contents. Keep these files beside the executable. The single-instance lock and IBKR order reference have changed. Do not run previous versions concurrently.
