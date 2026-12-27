# market-recorder 1.3

Extract to a writable folder on Windows x64 and open market-recorder.exe. No TWS required. The app uses HTTPS GET requests to data.alpaca.markets for historical SIP data and paper-api.alpaca.markets for the active asset list. It never places orders.

Enter your Alpaca paper key ID and secret. **Save** or starting a job creates market-recorder.ini beside the EXE. With **Remember on this PC** checked, Windows DPAPI encrypts both keys for your Windows profile. Uncheck it and click **Save** to remove stored keys. Scanner preferences are plain text. Keep the INI private.

## Historical scanner

For a quick check, use JUNS on 2026-12-18 from 07:58 to 08:45 ET. Set Gain % and RVOL to zero and keep the other defaults. Look for a hit around 08:35:02 ET. Restore Gain % to 15 for the default screen.

- Enter comma- or space-separated tickers or leave Symbols empty for today's active US equity list excluding OTC. This list can miss delisted or renamed stocks. Try their historical ticker explicitly.
- Dates include both endpoints and skip weekends. Times are Eastern, with an exclusive end at least 15 minutes in the past. Default hours are 04:00–09:30.
- The default screen takes the first qualifying trade per ticker per day at $0.50–20, at least 15% above the previous raw daily close and up 8% from the rolling low with 10,000 shares in the same 60 seconds. Splits can distort the prior-close comparison. Zero Gain % disables that test.
- Optional RVOL compares rolling volume with the corresponding time on up to five preceding sessions using time-weighted minute bars. A positive threshold requires a usable baseline.
- Minute bars narrow the search. Individual trades determine the alert using data through that trade. Differences in bar and trade eligibility can cause missed moves. Completed historical bar requests are cached in Cache beside the EXE. Close the app before deleting Cache to refresh it.
- Select rows with Ctrl or Shift and choose **Record selected**, or use **Record all**. **Record until 09:30 ET** is on by default, including when upgrading from 1.2. Recording starts three minutes before the alert minute by default, no earlier than 04:00. It stops just before the opening bell, even when the scan ends earlier. The opening print is excluded. Set Until ET to 09:30 or earlier. Uncheck the box to use Post min and allow later scans. Fixed windows include the alert minute and the specified number of minutes after it, subject to the 20:00 ET and historical data cutoffs.
- Use **Pause** to suspend work. After reopening, **Load last scan** restores the latest nonempty alerts.csv with the saved starts. The current checkbox and Post min determine the ends, including for 1.2 scans. Check the Record ET column before recording. The original scan CSV stays unchanged. A longer recording gets a new folder and leaves earlier exports intact. Repeat **Record all** to skip matching completed exports. Keep Recordings/Completed and the recording folders together.

Scan results are in Recordings under a UTC run folder. Recording creates a separate run folder with alert.txt in each symbol folder. Use the precise alert time to exclude pre-alert entries in simulations.

## Diagnostics

Under **Single / diagnostics**, choose **Run diagnostics**. The custom symbol and time fields are ignored in this mode. First expect an AAPL SIP access check. Then the app runs five independent tests with US Eastern times and exclusive end times.

| Symbol | Date | Window | Purpose |
| --- | --- | --- | --- |
| JUNS | 2026-12-18 | 07:58–08:45 | News window |
| MI | 2026-10-05 | 08:10–08:50 | Compare IBKR trade and quote counts |
| SVRE | 2026-11-18 | 04:30–05:10 | Compare early premarket |
| DKI | 2026-10-08 | 06:30–08:15 | Previous empty IBKR ticks |
| HKIT | 2026-10-08 | 07:00–09:30 | Availability sample only |

**Open output** opens the Recordings folder beside the executable, regardless of the working directory. Each run gets a new UTC folder. Share just diagnostic.txt from the newest run for the first check. It contains no headers, account identifiers, server response text, keys or local paths. It reports prices, counts, timestamps, gaps, HTTP retries, decoded bytes and elapsed time including processing. IBKR and SIP trade eligibility and quote updates differ. Counts need not match. An empty result does not establish why the data is missing.

HTTP 401 or 403 stops the run. Check the key pair and SIP access. HTTP 429 waits and retries up to three times. Requests are sequential with a 340 ms minimum pause. Cancel may wait for an active Windows network operation or file write. Partial directories can remain after cancellation. Only completed exports have a finished session.txt.

## Custom windows

Enter a historical ticker, date and Eastern start/end between 04:00 and 20:00. Use **Record window** for the exact interval or **Find move + record** to scan that ticker in the specified interval. The latter selects the first completed minute with a high at least 8% above the open and volume at least 10,000. It includes up to three minutes before the alert and 30 after, clipped to the requested window. No match saves minute data only. Historical symbols are queried literally with asof=- and unadjusted bars. Use the original ticker. The interval must end at least 15 minutes ago.

## Data and simulation

Each symbol folder contains minutes.tsv, trades.tsv and quotes.tsv with original epoch nanoseconds. Trades include up to 15 minutes of warm-up. Bars include five calendar days of history. Quote sizes before November 3, 2025 are treated as 100-share lots for the adapter. Raw sizes remain unchanged in quotes.tsv.

The replay subfolder is for tools/replay only. The legacy historical adapter groups events by second and places quotes before trades. It filters unusable quotes and approximates Last eligibility by condition code, keeps odd lots and extended-hours trades, assumes a 0.0001 minimum tick with the strategy's usual one-cent floor at $1, and builds five-second warm-up bars from trades. If the preceding 15 minutes are empty it tries the last earlier active minute. This is not an exact replica of IBKR. The offline runner can trade from the start of the export, including pre-alert context. Gate entries separately when studying scanner delays.

## Building

From this directory run build.cmd with Zig 0.14.1 on PATH. The only project dependency is ../../src/ibkr/wire.hpp. For the portable synthetic test, compile test.cpp with g++ -std=c++17 -o check and run ./check with a fresh output directory argument. Feed its replay subfolder to tools/replay/replay.py for an end-to-end check.

Compile scanner_test.cpp the same way and run without arguments for synthetic scanner tests. Optionally supply recording directories containing trades.tsv to inspect historical triggers.
