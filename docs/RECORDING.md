# Market recorder

## Automatic recording during automation

Every successful Start in Shadow, Paper or Live creates a timestamped folder with `_auto_SYMBOL_` in its name, under Recordings beside stonker.exe. One recording spans the entire activation, including waiting, skipped entries and successive trades. Stop buying continues recording while the controller manages shares. Closing the monitor only hides it. Recording ends when monitoring ends, including Take over, disconnect or shutdown. Wait for the saved status before copying a folder. There is no automatic deletion.

The recorder follows the original contract and feed IDs through main-ticket changes. It uses the controller's existing subscriptions and is independent of the manual recorder. A file error or queue overflow affects the recording only. Check the monitor and stonker.log for errors, and verify the end marker in session.txt.

- **session.txt** contains the activation settings, version, route, timing source, initial quote ages, coverage and completion markers. The mode field describes the broker connection. The activation line identifies Shadow, Paper or Live execution.
- **market.tsv** starts with five snapshot rows at elapsed time zero. These represent the known contract and contract end, market data type, bid and ask. Use the recorded bid and ask ages when testing freshness. Following rows carry the observed contract-specific Level 1 updates, Last ticks and historical candle replies. Match streams by name rather than assuming request IDs. IB errors contain only request ID and code.
- **automation.tsv** contains decision changes, audit records including simulated trades, and controller steps. Step details give elapsed worker milliseconds and projected broker epoch milliseconds separated by a space. Steps show how incoming ticks were grouped for decisions.
- **actions.tsv** records broker order actions for the monitored contract. **halts.tsv** records halt events. Simulated trades appear in automation.tsv.

The tracks share sequence numbers and elapsed microseconds from a monotonic clock. These measure local processing order and timing. Broker batching, transport and the local worker affect arrival times. Historical candles are warmup data. Their callback times do not indicate when the underlying trades occurred.

## Historical download

Connect to TWS or Gateway and open **Record**. Click **Historical download** to expand the section. Click again to collapse it. The section starts collapsed each time you reopen the recorder. Collapsing it keeps any download running. Enter a US ticker, date (YYYY-MM-DD), start and end (24-hour HH:MM) in New York time. Use a completed interval on one trading day between 04:00 and 20:00 ET. The first second is included and the end is exclusive. Click **Download**. Market data permissions for both trades and quotes are required.

The downloader resolves the contract and requests two days of one-minute candles and one hour of five-second candles ending at the start of the interval. Only completed warm-up bars are retained. It then pages through extended-hours trades and top-of-book bid/ask changes including sizes. Progress shows the latest exported time in ET and the fraction of the selected time interval covered. Tick density varies. The rough ETA updates only as market time advances and disappears during pacing waits.

If a download reports missing trades or quotes, search `stonker.log` for `History` followed by the ticker. The summary gives the contract ID, requested UTC range and saved counts. Check the lines above it for `BID_ASK` or `TRADES`, request ID, page start (`cursorUTC`) and any IBKR code and message. An empty tick reply means the page contained no ticks. A first tick outside the range means the earliest returned tick was at or after the excluded end. The recording window uses New York time. The log uses UTC.

The Windows taskbar shows the historical download on the Market recorder button. It pulses during startup, then shows the same percentage as the recorder. Hiding the recorder moves the indicator to the main window if visible. It clears on completion, cancellation or failure.

**Settings → General → Skip size-only quotes** is off by default. Choose **Save settings** to remember this option for future historical downloads. It leaves running downloads, live recordings and automatic recordings unchanged. Turning it on asks IBKR to omit bid/ask updates that only change size. This can reduce quote pages. Trades and quote price changes are still requested. Fewer quote refreshes can affect freshness checks during simulation. Historical exports include the selection in session.txt as ignore_size_only.

The downloader requests one page at a time with at least 1.1 seconds between requests and a longer delay for identical requests. The small-bar request budget is separate. If IBKR reports a tick pacing violation, stonker backs off, retries the same page and applies a conservative rolling budget to further tick requests until exit. Other API activity can affect IBKR pacing. A new download starts a separate folder and does not resume an older version’s partial download.

stonker sorts each complete history page by second, preserving the order of ticks within the same second. It ignores ticks before the requested page boundary. If an entire page is older than requested, stonker retries that boundary once and marks the download incomplete if it repeats. See stonker.log for affected requests and session.txt for overlap_ticks and reordered_pages.

**Hide** keeps the download running. **Cancel** stops further requests. Disconnecting or quitting ends the download. **Open download** opens its separate Recordings folder. A cancelled, failed or incomplete download can leave partial files. Check the final end marker and counts in session.txt. A missing candle series is flagged because it can prevent automation initialization.

The files follow the v2 layout below. For mode=historical, elapsed_us represents broker time in whole seconds from the chosen start. The contract and warm-up events are at zero. Each quote produces synthetic L1 price and size updates for both sides. The feed-type marker enables offline decoding. Last messages wrap historical trades. Within each second, quotes are written before trades and each stream retains IBKR order. The actual interleaving, receipt latency and exact spread at each trade are unknown. This can change simulated triggers and fills. The order and halt tracks contain headers only. No orders are sent and the active ticket and live recorder remain independent. This feature exports data for offline simulation. There is no built-in replay screen.

## First session

1. Open stonker and connect to TWS or Gateway. Recording works while disarmed. Use a writable location for stonker.exe and keep the PC awake.
2. Click **Record** at the bottom of the ticket. Enter one to three different US stock symbols, one per field. Start a little before your intended window to allow for contract lookup and subscriptions. The fields are remembered.
3. Click **Start**. Check each row for **Live**, a changing L1 count and a trade count. Both the ticket and automation remain available. Switching the ticket symbol leaves the recording list alone. Hide or close the recorder window to return to the ticket. The footer shows **REC** while active.
4. Click **REC** to reopen the window. Press **Stop**, wait for **Saved**, then **Open folder**. Keep all four files together. Each Start creates a fresh folder under Recordings next to stonker.exe. Folder names use UTC.

Recording runs until Stop, disconnection or stonker shutdown. A disconnect ends the session. Reconnect and start a new recording to continue. No schedule, automatic restart, backfill of live gaps or playback is included. Abrupt termination can lose recent events. Check session.txt for an end marker.

## Changing tickers during recording

Edit any of the three fields and press **Enter** or click **Apply**. Fill an empty field to add a ticker, overwrite one to replace it, or clear one to remove it. Keep at least one distinct ticker. The table shows the active list. Until you apply, the old list keeps recording.

Applying stops capture for removed tickers immediately, even if IBKR later rejects a replacement. New tickers begin with contract lookup. Unchanged tickers keep their subscriptions and counts, even if you move them. The session folder and timer stay the same.

In session.txt, symbols= gives the initial list. Each symbols_at_us= entry gives elapsed microseconds and the new list. The closing summary includes removed feeds. A ticker removed and added again has separate coverage rows for each interval.

## Clock source

Check the clock beside Market recorder before starting. A positive IBKR offset means the PC is behind. With a fresh sample, the UTC folder name and start_utc_us come from the synchronized clock. If sync is unavailable, recording still starts and shows PC start time. This origin stays fixed, including if the clock syncs later. All tracks continue using the same monotonic microsecond timer.

session.txt records clock_source (ibkr_ms, ibkr_sec or pc), start_pc_utc_us and clock_offset_us (recording origin minus PC time). Broker-based sessions include sample age and round-trip time in milliseconds. The microsecond format does not imply microsecond accuracy. Files from older versions retain their original PC timestamps.

## Coverage

Each stock requests SMART USD stock contract details, streaming Level 1 market data and tick-by-tick Last. Level 1 includes the price, size and other standard updates IBKR delivers. It can aggregate changes. Last is the same trade stream used by stonker automation. This build does not request Level 2 depth, tick-by-tick BidAsk or AllLast. No direct connection to other charting platforms is used.

stonker requests two days of one-minute trade bars and one hour of five-second bars per symbol, including extended hours, so future replay can initialize indicators. The two historical streams are tagged separately. Their bars can overlap the start of the live session. Historical request failures do not stop the other feeds.

- **Unconfirmed**, **DELAYED** or **FROZEN** means live Level 1 coverage is unverified or unavailable. Check TWS market data subscriptions for the symbol and API session. The files retain the actual callbacks and feed type.
- **Need bid/ask** means one or both positive quotes have yet to arrive. **No trades yet** can mean an inactive stock. **Quiet** means no Level 1 price, size or Last update for over 15 seconds. The last event column is the age of the most recent of those updates.
- **Last pacing** means a recent request for that stock needs time to expire. stonker waits up to 16 seconds and shares an active Last subscription with automation when possible.
- **REC !** means inspect the recorder. An IB code identifies the affected stream. Healthy streams keep recording. Data requires permissions and market data capacity. Counts show what arrived and cannot prove completeness.
- A file error or full writer queue stops capture and marks the session incomplete. Check free space and write permissions. A dedicated thread flushes the three event files about once per second and drains pending data on a normal stop. stonker.log is independent.

## File format v2

The market, action and halt tracks are tab-separated UTF-8-compatible ASCII for normal US ticker and numeric fields. Each starts with a header. Merge by the shared increasing seq field. elapsed_us measures local receipt or submission time from the start using a monotonic clock. Add start_utc_us for approximate UTC microseconds. A broker trade timestamp inside a message can have lower resolution. Use seq for ties.

| File | Contents |
| --- | --- |
| session.txt | Format version, UTC start, selected symbols, API version, account mode, final per-symbol coverage, total event count and end reason |
| market.tsv | Symbol, stream, incoming TWS message ID and raw protobuf payload encoded in hex. IDs omit the wire offset of 200. For broker errors, only the request ID and code are kept. |
| halts.tsv | HALTED, ALREADY_HALTED, HALT_TYPE, INDICATIVE, INDICATIVE_CLEARED and RESUMED events. detected_ms measures milliseconds since local detection. The indicative auction price can change. |
| actions.tsv | Initial position at contract resolution, working stonker orders, submissions, cancellation requests, order state and cumulative fill changes. Includes side, size, route, limit, order ID, filled, remaining, average fill, whyHeld and source. |

Earlier v1 recordings have no halts.tsv. In v2, include this track when checking sequence continuity. Raw halt markers on the Last stream do not increment the trade counter.

Streams are contract, l1, last, 1min and 5sec. Decode the hex into bytes and use wire::Msg on the payload. Use the repeated-bar reader for message 17. For playback, map the recorded request IDs to each symbol and stream. Feed historical data only into initialization, never as new trades. Use Last for live trade bars to avoid counting Level 1 last prices twice.

The action track covers orders sent through stonker for the selected symbols, including manual and broker-connected strategy orders. The position column is the starting share count on position rows and the order's initial position where available on order rows. Missing fields use -- or an empty value. Fill snapshots are cumulative. Repeated snapshots must not be summed. A submit is an attempt, not evidence of execution. Orders from other clients, blocked keystrokes and local Shadow simulations are excluded. The action count includes position snapshots.

A future replay can omit actions.tsv or overlay it in sequence. Recordings are local files and contain trading details. Keep them separate from live order entry.

## Scanner replay timing since 0.16.3

With **Record** enabled, the scanner writes `dispatch.tsv` alongside the existing files. The new file describes the order in which stonker processed inputs and stepped the simulations. It uses the same monotonic receipt timeline as the other tracks. It contains no performance counters.

Read rows in file order. Do not sort by timestamp or deduplicate equal sequence numbers.

- `input` points to the matching `market.tsv` row by `seq`. Its detail is the symbol. Use `worker_ms` for local timers and `broker_ms` divided by 1,000 with integer truncation for the projected broker second. Neither field increases the timestamp resolution supplied by IBKR.
- `step` marks one pass through the attached Shadow slots. Its sequence is the last global event number **before** stepping. Apply all inputs through that number, then step once with the supplied clocks. Several steps may share one sequence, even when no new market messages arrived. The step does not consume a global sequence number. A feed may be warming up or have no eligible entry.
- Step detail begins with wall-clock epoch milliseconds used for dashboard freshness, followed by ordered `symbol=mask` pairs. Each decimal mask records which strategies were allowed to look for entries. A clear bit does not stop management of an open position. The strategy still applies its own setup checks, cooldown and fill rules.

| Bit value | Meaning |
| ---: | --- |
| 1 | Main Pullback eligible |
| 2 | Squeeze eligible |
| 4 | Current Pullback with early exit |
| 8, 16 | 10,000 shares, standard and early exits |
| 32, 64 | 17,500 shares, standard and early exits |
| 128, 256 | 25,000 shares, standard and early exits |
| 512 | Halt active |
| 1024 | Combined Pullback entry gate (since 0.16.4) |
| 2048 | Combined Squeeze entry gate (since 0.16.4) |

For Combined, a gate indicates eligibility before order arbitration. Respect the pending reservation, first fill, attempts and cooldowns. In `scanner.tsv`, `combined.owner` records the first fill and `combined.resume` identifies a returning Pullback owner. Strategy events use `combined.pullback.` and `combined.squeeze.`. Exclude `combined.unfinished` and `combined.cancelled` from closed results. See [Combined](SCANNER.md#combined-comparison-in-0164).

Use `scanner.tsv` for activations, removals and outcomes. Preserve each feed's lifetime, halt state, losses and cooldown on reselection. Record-only sessions have inputs without Shadow steps. Older folders lack the exact scanner schedule.

## Historical Alpaca source files

Use `trades.tsv` and `quotes.tsv` directly for precise replay. Their integer `utc_ns` timestamps preserve Alpaca's supplied event times. The optional legacy IBKR-compatible export in `replay` groups records by second. Neither historical export contains a live stonker worker schedule. Any historical batching and execution delay are simulation assumptions.
