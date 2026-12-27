# stonkerMarketRecorder 1.1

Standalone 64-bit Windows historical data utility. Unzip to a writable location and launch stonkerMarketRecorder.exe. It uses only HTTPS GET requests to data.alpaca.markets. No TWS, account or order connection. Use your Alpaca paper API key ID and secret key, not your password. Both inputs are masked. Close the tool to clear the session. Never send keys with a report.

## First run

Choose **Run diagnostics**. The custom symbol and time fields are ignored in this mode. First expect an AAPL SIP access check. Then the app runs five independent tests with US Eastern times and exclusive end times.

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
