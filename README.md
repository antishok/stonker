# stonker | Windows x64

A native Win32 C++17 ticket for one IBKR account with a manual ticket and a separate automation ticker. Uses the TWS socket API directly over IPv4 localhost, client ID 37. No webview, CMake, Python, IB SDK or Visual Studio required. The included unsigned executable was cross-compiled and inspected. Windows UI and real IBKR connectivity have not been tested. Start with paper.

## Changes in 0.14.16

Every successful automation Start records the monitored ticker under Recordings, even if no entry occurs. See [recording details](RECORDING.md). Switching the main ticket or starting a separate manual recording leaves that session intact. The Monitor ticker now shares the main ticket's recent-symbol dropdown, inline completion, mouse selection and keyboard navigation. Keep your existing stonker.ini.

## Changes in 0.14.15

Paper and Live now use net losses for the After a loss filter and daily risk budget. Each filled order uses the configured fee estimate until IBKR reports fees for all its filled shares. The controller recalculates losses on updated reports, including after Stop on the same connection. See AUTOMATION.md for settlement limits. Keep your existing stonker.ini.

Windows File Properties, the window title, startup log, diagnostics and automation activation log read the same executable version. To bump the build, edit the version components in resources/stonker.rc and run build.cmd. The tests run without the application resource.

## Changes in 0.14.14

Automation settings are grouped under headings. Choose Shadow → Execution to switch between simulation and the connected account. The same tab holds the simulated fill model, delay and slippage. Estimated fees still apply to every mode under Risk. Scroll each tab independently with the mouse wheel, scrollbar or Page Up and Page Down. Save and Discard apply across all settings tabs.

Keep the existing stonker.ini beside the executable. This release preserves setting keys, default values and trading behavior.

## Changes in 0.14.13

Automation → Filters adds an optional chop filter. Choose After a loss to check the direction of recent price movement before re-entering, or Always to check every setup. Off keeps existing behavior. See [automation details](AUTOMATION.md) for examples and replay results. Keep your current stonker.ini.

## Changes in 0.14.12

Automation → Exit → Trailing candles controls the previous low used after taking profit. The default follows the entry interval. Automation → Shadow → Shadow fills now defaults to delayed, size-limited simulation with a 100 ms delay and zero extra slippage. The instant model remains available. See [automation details](AUTOMATION.md).

Keep the existing stonker.ini beside the new executable. The update ships without a replacement settings file.

## Changes in 0.14.11

Orders shows IBKR fees per order and **Day fees** for all available USD stock executions on the connected account, including orders hidden by a history filter. Each execution ID counts once. A later fee update replaces the earlier amount. In compact rows the fee follows average fill. Three dots indicate missing reports and a + after the daily total indicates incomplete coverage. The total depends on execution history available from TWS. Non-USD fees are not converted.

Automation → Risk includes a fee estimate per side and an optional per-order minimum. All automation modes use estimates for sizing, targets and breakeven. Shadow uses simulated fees and Paper/Live use reported fees for net results. See [automation details](AUTOMATION.md).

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

Open **Record** and click the **Historical download** heading to fetch past trades and quotes from TWS or Gateway. Enter a ticker, trading date and completed interval in New York time. See [RECORDING.md](RECORDING.md) for timing and replay limitations.

Click any of the three bindings at the top of **Settings → Hotkeys**, press a new combination, then save. Arm defaults to F5, Automation to F6 and Ticker to F1. These shortcuts work locally. Automation and Ticker also work in the automation monitor. Existing preset conflicts must be resolved before saving. Restore defaults resets the three bindings and the trading presets.

The recorder and automation windows now stack independently. Closing either hides it. Exiting stonker ends downloads and recordings.

## Ticker entry in 0.13.11

Start typing in the main window or Automation Monitor to replace the shared ticker. Press Enter to load it or Esc to cancel. While automation runs, edit the main ticker independently. The monitor follows the main ticker again when automation ends. Loading a ticker keeps the current arming state and clears any manual limit price.

## Automation in 0.13.10

The Monitor shows gross trade and session returns. Executions includes the full trade return on each closing sale. Entry and Risk now offer independent Cents and % selectors for the four price buffers. Existing values stay in cents. The automation log includes the settings, sizing calculation, fills, targets and exit reasons. See [Automation](AUTOMATION.md) for examples.

## Earlier automation updates

The monitor now counts live bid and ask size updates toward quote freshness for the selected ticker. Each side has its own timer. The Last trade check is unchanged.

Enlarge the automation window to see more rows in Decisions or Executions. The monitor now tracks position, realized and unrealized P&L, total P&L and closed trade outcomes per mode across monitoring sessions on the current connection.

The watch timer defaults to off in every mode. Existing 120-second settings migrate to off. Set a positive timeout in Entry to enable it. Monitor separates feed pauses, trade previews and simulated fills, with 500 scrollable decisions. See [AUTOMATION.md](AUTOMATION.md).

## Upgrading to 0.13.4

Close the previous app. Rename your existing settings file to `stonker.ini` and its section header to `[stonker]`. Rename each account risk file to `stonker-ACCOUNT.risk`, keeping the existing account ID and contents. Keep these files beside the executable. The single-instance lock and IBKR order reference have changed. Do not run previous versions concurrently.

## Trading halts

**Settings → General → Halt indicators** is on by default. Turn it off and save to hide the ticket, portfolio and recorder indicators. Automation checks, broker messages, log entries and recording events remain active. The indicator does not change manual order behavior.

stonker shows a red HALTED strip with the reported reason and minutes and seconds since stonker detected the halt. An optional Indicative price comes from IBKR auction data and can change before trading resumes. stonker clears the price on withdrawal or resumption. The strip turns green for ten seconds on an explicit resume signal. Affected portfolio rows show HALT or LIVE temporarily in the Last column. Opening the recorder shows the details for recorded symbols. There is no halt sound.

stonker uses IBKR halt status 49 and recognizes paired zero-price, zero-size halt and resume markers when available on a Last stream. A quiet quote or an unknown status does not confirm a halt or resumption. Some symbols and feeds lack these signals. A missing label does not establish tradability. IBKR may require the symbol on a TWS watchlist for status zero. stonker requests auction data only during a halt, using a separate subscription so unavailable auction data does not affect normal pricing.

## Clock synchronization

stonker requests time from TWS or Gateway on connection and every minute. It prefers milliseconds and falls back to whole seconds if needed. The automation monitor and recorder show the latest measured IBKR minus Windows offset. Copy quote info includes clock status. Search stonker.log for Clock sync. File log timestamps still use Windows UTC so you can compare them with other local logs.

The clock advances using monotonic elapsed time. Corrections are applied gradually. stonker ignores samples with round trips above 500 ms or jumps above 1.5 seconds from the projected broker time. If it stays stale, reconnect to obtain a fresh baseline. Windows settings are unchanged. Manual trading remains independent of sync. Automation requires a sample less than five minutes old to start or enter a new trade. Existing position management continues. See [RECORDING.md](RECORDING.md) for recording fallback behavior.

## Record market data

Click **Record** on the ticket, enter up to three tickers and choose **Start**. While recording, edit or clear fields and press **Enter** or **Apply** to update the list. Hide the window to continue trading. Click **REC** to stop and open the session folder. See [RECORDING.md](RECORDING.md) for coverage, diagnostics and the market and action tracks.

## Status history

Hover over the message at the bottom of the ticket or Settings to see the full text. Click the message to open a resizable history window with local timestamps and the latest message first. Scroll through the entire current session in one list. Select text to copy it. Updates pause when you scroll away from the top or select text. Latest returns to live updates. Esc closes the window.

History is separate from stonker.log. Hover previews and Settings hints stay on the bar only. Status changes are recorded even during previews. Identical consecutive messages appear once. Closing the history keeps the entries until you exit stonker. Global hotkeys still work system-wide.

## Hover help

Hover over a setting label, input or action in Settings or Automation to read its explanation. Settings → Advanced → Tooltip delay also controls status bar tooltips. Choose 100, 250, 500, 750 or 1000 ms, or Off. The default is 500 ms. Save settings to apply. The separate arrow repeat delay affects only held size and price controls.

## Pullback automation

See [AUTOMATION.md](AUTOMATION.md) for setup, local stops, exit retries and recovery. Click Auto to configure. By default F6 starts or stops new entries, F1 focuses the ticker and F5 controls manual arming. Automation defaults to Shadow. The rest of this guide describes the manual ticket.

## Startup and account mode

stonker starts in PAPER. By default it tries once to connect to the saved endpoint, restores the last ticker and stays disarmed. The default TWS paper port is 7497. Start TWS or Gateway first, or click Connect after login.

**Settings → General** controls the endpoint, default route, startup and window behavior. **Hotkeys** holds the presets and shortcut editor. Save settings and Discard apply to all three tabs.

- Arm on startup is off by default. Enabling it turns on automatic connection and ticker restore. Turning either off also disables automatic arming.
- stonker can arm once within 30 seconds of launch after confirming the paper account and resolving the saved ticker. No saved ticker, a failed connection, a manual reconnect, starting a ticker edit or opening Settings cancels that startup attempt. LIVE still requires explicit confirmation. No order is sent on startup.
- Minimize to tray is on by default. Switch it off to minimize to the taskbar. Start minimized and Always on top are independent options, both off by default.
- Choose 2, 3, 5 or 10 seconds for idle ticker edits, or Never. Esc still reverts the edit.

TWS or Gateway controls the actual login. stonker mode selects the saved API port and checks the account reported by the broker. A mismatched account stops the connection. The automation popup also offers a local Shadow simulation. Paper orders go to the IBKR paper session. For live trading disconnect, select LIVE, enter the exact live account ID and reconnect to a live session. Arming live trading requires confirmation.

The executable includes the stonker icon in eight sizes for Explorer, the taskbar and the notification area. Keep the resources folder when rebuilding. No external icon file is needed to run the executable.

## stonker.log

stonker appends UTC events with millisecond timestamps next to stonker.exe. A dedicated writer rotates at 2 MiB and keeps one backup named stonker.log.1. If the queue fills, the writer reports the count of dropped events. Logging failures do not stop trading.

The log records connections, contract IDs and venues, quote requests, retries, first valid bid/ask, missing confirmation after three seconds, feed-type callbacks, IB codes, order submissions and blocks, cancellations and fills. Order changes include the callback source and whyHeld when supplied. Duplicate status snapshots are suppressed. It skips individual quote updates. Order messages include broker rejection text with the connected account number and common U/DU account patterns masked. The advanced rejection JSON is excluded. It contains trading details including symbols, prices and quantities. For debugging, share only the relevant section.

### Reconciling manual trades

- **Submit** identifies manual or automated orders independently of manual or automatic price selection. Account mode and quote feed type are separate.
- **BrokerFill** gives execution ID, side, individual shares and price, cumulative shares and average, exchange and broker time. Use individual shares and price for gross cash flow. Cumulative quantities include earlier fills.
- **BrokerFees** uses the same execution ID. Commission and fees, currency and realized P&L come directly from the broker. A missing value appears as --. Fees can arrive later. Use the latest report per execution ID, including across restarts. Avoid subtracting fees again from a broker figure that already includes them.
- **BrokerPnL** records account and ticker daily, realized and unrealized values on receipt. Changes in position size or realized P&L log immediately. Market-only changes log at most every 30 seconds. Disconnect logs the last available account snapshot. These are levels, not amounts to add across lines.
- **replay=1** marks requested history. Reconnecting can recover earlier fills and fees when IBKR supplies them. An existing order may lack its original source after restart. Shadow fills stay in the separate automation log entries.
- **OrderMessage** and **OrderReject** include the available broker explanation. Check messages for sensitive details before sharing a log.

## Quote diagnostics

Load a ticker, wait about 40 seconds and click Copy quote info at the bottom right. It copies the symbol, API version, feed type, tick counts, latest price fields, history state and broker error numbers. It leaves out account identifiers, raw error text, orders and positions.

When the stream has no last trade after four seconds and live data is unconfirmed or unavailable, stonker requests historical TRADES data for one-minute bars. It repeats this request once a minute while the last price is missing and the feed is non-live. If IBKR returns data, the latest returned bar close appears as 1 MIN BAR with its UTC start time. This is a historical value. stonker never uses it for order pricing. The timestamp changes only when IBKR provides a newer bar. Advisory 2188 is recorded in the report and does not override a successful historical response. Streaming last trades take priority. A new ticker resets both the report and the historical value.

When a quote subscription stays silent, stonker replaces it with a fresh subscription after 5, 15 and 35 seconds from initial subscription. It stops retrying once a last price, bid or ask arrives, a live or frozen stream is confirmed, or a blocking data error is recorded. Late ticks for replaced requests cannot update the ticket. These retries apply only to quotes. Manual orders are never automatically resubmitted. Managed exits have separate rules.

The report includes the TWS market data farm readiness notice (2104), historical farm notice (2106), earlier stream counts and the number of price messages received for other request IDs. These are observations rather than a guarantee that a specific exchange is online.

## Portfolio and ticker history

Portfolio lists open positions first, followed by positions closed during the connection. Reopening a contract reuses its row. After a reconnect, only positions TWS sends again are available. Closed rows show zero shares and zero market value, with no Close action.

The six columns show ticker, daily P&L from IBKR, signed shares, market value, average cost per share and last trade price. For USD stocks, market value falls back to shares times last when the broker value is unavailable. A ~ marks P&L from a previous quantity while waiting for IBKR to report the current size. If no final update arrives this can differ from final P&L. A dim last price on a closed row is the cached quote at closure. stonker releases the background quote line on close. Missing data appears as --. Narrow windows put the last three columns on a second line.

 Positive quantities are long and negative quantities are short. Portfolio stays on the left. Orders on the right shows working orders first and today's activity below. Each side has independent page arrows when needed. Scroll over either side to change its page.

Load a ticker and press F5 to arm. Each whole-share USD stock has a Close button. Hover to preview. Clicking sends the full exit immediately using that row's bid and ask, the Exit preset's reference, buffer and route. The ticket's manual price is ignored for portfolio clicks. The loaded ticker and its shortcuts stay unchanged. A click is rejected if the quantity changed, the quote is unavailable, or a working order blocks the exit. For a manual paper exit without quotes, load the symbol, enter the limit and use Exit Position on the main ticket. Fractional positions and other instruments are marked TWS. stonker requests market data for held USD stocks, which uses additional market data lines.

With the main window focused and the cursor outside an input, type an English letter to replace the ticker. Click empty space to leave a numeric field. Click the ticker for the 20 most recent distinct symbols, or press F1 and type. The dropdown filters by prefix. Keep typing to replace the suggested suffix, use Up and Down to choose, and press Enter or click a row to load it. Esc or the configured idle timeout (three seconds by default) restores the last submitted ticker without clearing the manual price or restarting quotes. Exact matches win. F5 toggles arming in the main window. Esc no longer disarms.

## Size and price arrows

Click an arrow or press Up or Down in a focused field. Press or release a modifier mid-hold to change the step immediately. Ctrl takes priority if both keys are held.

| Field | Plain | Shift | Ctrl |
|---|---:|---:|---:|
| Size in shares or dollars | 1 | 10 | 100 |
| Price | $0.01 | $0.10 | $1.00 |

**Settings → Advanced** lets you enter six independent steps. Enter positive whole units for size and positive USD steps with at most two decimal places for price. Steps that would reach zero or go negative leave the value intact.

- Holding an arrow button or key always repeats and accelerates. Repeat arrows after sets the pause before repetition starts. Older speed and repeat settings are ignored.
- Price starts at Last by default. Choose Bid, Ask, Midpoint or Manual only. When Price is empty the first arrow applies a step to the selected reference rounded to displayed precision. With Manual only or a missing quote, type a price first.
- Select on focus highlights the contents of Size and Price when entering the field. Mouse wheel steps are off by default. To use the wheel, enable it and keep the pointer and keyboard focus on the same field. Shift and Ctrl work as usual.

**Ticker entry** lets you turn off inline completion while keeping the filtered dropdown. With completion off, Enter loads exactly what you typed unless you picked a suggestion. After loading a ticker, focus can stay on Ticker or move to Order size or Price.

**Portfolio & orders** lets you hide closed positions without losing their session data. Completed orders can show all tickers, only the loaded ticker or no history. Working orders from every ticker remain in the list. The filters only affect the display.

Reset advanced restores only this tab. Save settings commits the changes to stonker.ini. Discard abandons them.

## Manual price

Leave Price blank for Auto. Enter a USD limit to override the price basis and buffer on every main ticket order, including Buy, Sell, Trim, Exit and preset hotkeys. Dollar sizing uses the entered limit. Off-tick or incomplete prices are rejected. Pressing Enter in Size or Price ends editing. Clearing Price restores Auto. The price stays in effect across orders until cleared, a ticker change or reload, Settings, or a disconnect. It is never saved.

Verified PAPER accounts can submit manual limits without quotes. LIVE still requires a live, uncrossed bid and ask. Order shortcuts stay active during edits. Use the top number row if numeric keypad shortcuts are assigned.

## Quote display

stonker requests live data with delayed fallback for each ticker. A verified PAPER account can arm once the contract is resolved, even before quotes arrive. Paper orders can use a delayed bid and ask without the live-feed age check. With Auto pricing, a missing or crossed book, frozen quotes or an unconfirmed stream blocks a submission immediately. Orders are never queued waiting for prices. Historical bars, previous closes and last trades alone are never used as substitutes for a bid and ask. When no last trade is available but a previous close arrives, it appears under PREV CLOSE. Missing fields stay blank or show dashes. The live quote requirement for trading is unchanged. If an IB error appears, check the number and text alongside the feed type.

## Window and shortcuts

Resize or maximize the window. Its normal client size is saved on exit. The minimum client area is 600 by 560 logical pixels. Narrow layouts keep the spread in the quote status line and use two lines per row, keeping average fill first when available. Extra height adds order rows. Use the wheel for orders and the arrows alongside the quick actions to change pages.

In Settings, scroll over the preset list to change selection. Scroll over the editor to move its contents without changing presets. Save and Discard stay visible.

The Hotkeys tab contains 15 slots. The first three are the main Buy, Sell and Exit Position buttons. The other twelve appear as quick actions when assigned. Select a row, or choose + New and pick an action. Click the shortcut box and press the actual key combination. Use F1 through F11, numeric keypad digits with Num Lock, Shift with a top-row digit, or Ctrl or Alt with a letter, digit or semicolon. Shift can be added. Esc cancels capture. F1 without modifiers focuses the ticker. Global scope takes effect when you save settings. Clear removes the binding but keeps the button. Clear preset removes an extra action. Save settings applies the whole list. Discard reverts it.

The main size applies only to presets using Ticket size. Fixed shares and fixed USD ignore that field. Trim closes a percentage of the current position, rounding down to whole shares with a minimum of one. It also covers existing short positions. Exit closes the full position. Hover over an order button to preview the route, reference, buffer and current calculation.

Cross uses ask for buys and bid for sells. Join uses bid for buys and ask for sells. Midpoint uses their average. The buffer adds cents for buys and subtracts cents for sells. To join without crossing, use Join with zero buffer. Select Use default to inherit the default route.

Sell supports % of position for whole-share longs. The percentage applies to the remaining position at order time, rounded down with a minimum of one share. Cancel ticker applies to this symbol. Cancel stonker applies to all symbols. Both request cancellation only for active orders owned by stonker client 37. Neither closes positions. Disarm leaves existing orders working. The quick actions and their hotkeys require arming, while each order row also has its own Cancel button available while disarmed.

## Threading

The trading thread owns the Winsock connection, protocol parser, market data, positions, orders, pricing, validation, global hotkeys and sync timeout. It waits on the socket event, a command event and its own hotkey queue. It never calls the window or waits for the window to paint. The UI consumes the latest available snapshot and draws indicative previews. Execution recalculates from worker state.

Global shortcuts are registered when stonker starts and when leaving Settings. They stay registered while disconnected, disarmed or minimized. They are released while Settings is open for shortcut recording and when stonker exits. A global key is reserved system-wide, including while disarmed. Pressing it while disarmed shows the same message as the button and never queues a later order. Press F5 to arm after connecting and loading a ticker. If registration fails the entire ticket stays disarmed. Clicks, in-app shortcuts and F5 still require the Windows UI thread to receive input. Global shortcuts can submit with an out-of-date screen using the last armed settings and current broker data. A frozen screen cannot confirm a fill or disarm.

The window posts commands through a bounded single-producer, single-consumer queue. A full queue rejects the action and invalidates arming. Edits and disarming invalidate older trade commands. Each connection has a separate session number. Submissions older than 250 ms are rejected. These checks cannot recall an order already sent. Closing joins the worker before Winsock cleanup.

If moving to a new folder, bring your settings and risk files with you. Check the settings and test in paper first.

## First run

1. Extract the whole archive to a writable folder. Use a recent IB Gateway in IB API mode or TWS. Sign in to paper trading. Authentication stays with IBKR.
2. Under API > Settings enable socket clients if shown, restrict to localhost, and check the socket port. Read-Only API must be off for orders. Leave broker precautions enabled. Use a dedicated client ID of 37 for this program. No other client should reuse it.
3. Run stonker.exe. It starts in paper mode, disarmed by default. Defaults are Gateway paper 4002, Gateway live 4001, TWS paper 7497 and TWS live 7496. Choose the endpoint in Settings while disconnected. Set API port to the exact Socket Port shown in TWS or Gateway. stonker saves it separately for each combination of application and mode. A TCP refusal (10061) occurs before the API handshake. If TCP connects but the handshake fails, check for a TWS approval dialog and inspect the TWS API log. Client ID 37 must be free.
4. Allow automatic connection. Approve the local connection if your broker asks. Check the displayed account. This version requires one managed account, DU-prefixed for paper or U-prefixed for live. Live requires entering the exact ID after switching mode. The account ID isn't saved.
5. F1 focuses the ticker. Type a symbol, hit Enter and check the loaded symbol, spread and position. LIVE requires real-time data. Live prices remain valid without repeated ticks while the stream stays live and the book is valid. A silent feed stall without a broker error can leave old prices displayed. PAPER also accepts delayed bid and ask prices.
6. Set the size and click Shares to toggle USD. Confirm the previews. Press F5 to arm. **Buttons and configured shortcuts now transmit immediately.** Editing size, units or price keeps stonker armed. Arming stays on across ticker changes, Settings and changes in feed type. Order input pauses while editing a ticker and while Settings is open. Cancelling the edit resumes the previous ticker. Committing a new one waits for contract resolution. A disconnect ends the armed session. Registration or worker failures can also disarm. F5 also disarms while stonker has focus.
7. For a paper smoke test use a single share. Verify the submitted price, route, quantity, DAY and outside-hours flags in IBKR. Cancel an unfilled order and wait for confirmation. After a fill, check the position and test Exit. Compare P&L and order history after reconnecting. Check hotkeys locally before trying global scope. Do all of this on paper before considering live use.

## Execution

| Action | Default shortcut | Limit |
| --- | --- | --- |
| Buy $1,000 / $2,000 / $3,000 | Shift+1 / Shift+2 / Shift+3 | Ask + $0.05 |
| Sell 100% / 50% / 25% | Ctrl+Z / Ctrl+X / Ctrl+C | Bid − $0.05 |
| Sell 100% / 50% / 25% | Ctrl+K / Ctrl+L / Ctrl+; | Ask |
| Cancel all working stonker orders | Ctrl+Q | Across tickers |

All ten shortcuts are in-app by default. While armed, Ctrl+Z, Ctrl+X and Ctrl+C trigger sales even when a ticket field has focus. Disarm with F5 for normal text editing. Keep Price blank for the quoted limits above. A typed price overrides the preset limit. Dollar amounts are divided by the limit and rounded down to whole shares.

Fresh installs and unchanged 0.10.1 presets get these defaults. To replace customized presets, choose Settings → Hotkeys → Restore defaults → Save settings. Close at the top right discards unsaved edits across all tabs.

The settings screen accepts independent decimal cent buffers and keyboard combinations. Alt+F4 and the three configured app shortcuts are reserved. A star indicates global scope. Clear the shortcut to use only the button. Global shortcuts remain active when minimized. When tray mode is enabled, click the tray icon to restore. Closing or disconnecting leaves broker orders working. Reconnect manually and check the broker before retrying any uncertain submission.

Orders are DAY limits with outsideRth enabled. A crossing limit can fill partially, remain open or miss completely. An unfilled order may continue into the regular session. No overnight-specific order flags or market orders. stonker uses SMART for quote and contract lookup only by default. Settings has dropdowns for the default and each preset. ISLAND is first and replaces the old ARCA default on upgrade. Explicit preset overrides remain. ARCA is second. Other venues come from the loaded contract when available. Select SMART explicitly for automatic routing. Check valid destinations, direct-routing permissions and fees for your account. No automatic fallback. A consolidated quote may be on another venue. The app checks contract destinations and rounds conservatively using the reported minimum tick with a one-cent floor at or above $1 and 0.0001 below. Venue price rules can differ. A broker rejection is possible.

USD quantity is floor(amount / limit), excluding fees. For a sell this is a sizing estimate, since a better fill pays more. Whole shares only. Sell cannot open a short. Exit closes the selected stock's entire whole-share position, including covering an existing short. Exit does not cancel outstanding orders. Cancel a working order first and wait for the position to settle. One working order per ticker. No buying-power or leverage control is implemented.

## Scope and diagnostics

- P&L is account-wide as returned by IBKR, in its reporting currency. Realized, unrealized and daily values have broker-defined reset periods. A dash means unavailable.
- The order table shows USD stock orders from the open and completed snapshots and subsequent callbacks. The session date uses the broker handshake date where completion dates are available. Reconnect on a new trading day. History is limited to what IBKR returns. Other clients' orders are snapshots unless IBKR sends updates. Only client 37 orders can be cancelled. Avoid simultaneous trading of the same symbol in other clients.
- Some IB errors arrive without a final order status. If the ticket stays blocked or sync fails, verify orders and positions in the broker first, then reconnect. No automatic retry. A disconnect clears the local display.
- stonker.ini next to the executable stores the last submitted ticker, size, units, route, endpoint, shortcuts and buffers. Live mode, credentials, account ID and arming state are never persisted. Remove the INI while closed to reset.
- The socket implementation supports negotiated protocol versions 223 through 228. It implements a subset of TWS Protobuf messages directly. If the server is too old, update Gateway/TWS. This is independent software and has not been certified by IBKR.

## Build from a Windows terminal

Download the Windows x86_64 archive of Zig 0.14.1 from https://ziglang.org/download/ and extract it. In PowerShell, from this folder, adjust the Zig path as needed. Close stonker before rebuilding.

    $env:Path = "C:\tools\zig-x86_64-windows-0.14.1;" + $env:Path
    zig version
    .\build.cmd

## Source layout

| Folder | Contents |
|---|---|
| `src/ui/` | Win32 window, drawing, controls and user actions |
| `src/config/` | Preferences, defaults and validation |
| `src/trading/` | Order planning, presets, positions, worker loop and UI snapshots |
| `src/ibkr/` | TWS message encoding, socket transport and worker event handling |
| `resources/` | Windows icon and resource script |
| `tests/` | All five test suites and their runner |

The shared asynchronous logger lives in `src/stonker_log.hpp`. The UI owns a snapshot of the trading state. Changes to the ticket go through the worker queue.

For a UI change, start with `src/ui/window.hpp` for the window state and method list. The implementations are split by task.

- `window.cpp` starts stonker, handles Windows messages and exchanges commands and snapshots with the worker.
- `controls.cpp` handles ticker autocomplete, numeric inputs and edit control placement.
- `actions.cpp` dispatches clicks and shortcuts.
- `drawing.cpp` paints the main ticket, portfolio and orders.
- `settings.cpp` handles settings, preset editing and INI persistence.

## Tests

From the project root, run all suites with Zig on Windows. No account or network connection is needed.

    .\tests\run.cmd

The runner stops on the first failure. Test binaries go to `build/tests/`. The app build leaves `stonker.exe` in the project root, alongside your existing `stonker.ini`.

Engine tests use simulated callbacks. They cannot establish that IBKR accepts the wire messages, that a venue fills an order or that the GUI and hotkeys work on a particular Windows installation.

The worker test uses the production trader loop with simulated hotkeys, a synthetic clock and simulated broker callbacks. It holds the UI consumer idle during a buy, fill and exit. It also checks queue ordering, stale inputs, connection changes and failed hotkey registration. It does not test actual Windows event delivery.
