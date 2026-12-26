# Offline automation replay

Compare Shadow settings on the same historical IBKR ticks. The C++ runner uses stonker's own protobuf decoder, strategy, controller and fill accounting. It has no broker link. Python handles archives, parameter variations and CSV reports.

## Build and check

Run from the repository root. Use Python 3.9 or newer with the standard library. Rebuild after changing stonker's headers.

On Windows with Zig 0.14.1 in PATH, use PowerShell.

```powershell
New-Item -ItemType Directory -Force build | Out-Null
zig c++ -std=c++17 -O2 -g0 -target x86_64-windows-gnu -Isrc tools/replay/replay.cpp -o build/replay.exe
python tools/replay/test_replay.py
```

On Linux with GCC, run

```sh
mkdir -p build
g++ -std=c++17 -O2 -pthread -Isrc tools/replay/replay.cpp -o build/replay
python3 tools/replay/test_replay.py
```

The test builds a synthetic pullback, a partial entry and a stop. It also checks an unfinished position, invalid input and a variant that skips the trade. No private files are needed.

## Run a comparison

Supply a complete `stonker.ini` saved by the matching app version and one or more historical recordings. Each input can be a folder or a ZIP containing one `session.txt` beside `market.tsv`. Use a fresh output directory. For a quick check, run

```sh
python tools/replay/replay.py --ini stonker.ini --out build/check --seeds 1 Recordings/ABC.zip
```

For a paired comparison of the current settings, a five-second trail and a slower fill model, run

```sh
python tools/replay/replay.py --ini stonker.ini --out build/comparison --variant fast:trailPeriod=1 --variant slow:shadowDelay=300,shadowSlip=1 Recordings/ABC.zip Recordings/XYZ
```

Use `python3` where needed. Each `--variant NAME:key=value,key=value` starts from the same baseline. Use [automation setting names](../../src/automation/settings.hpp) without the `auto.` prefix. Choices are zero-based. For example, **Automation → Exit → Trailing candles** uses 1 for five seconds and 5 for one minute. **Automation → Filters → MACD above signal** uses `signal=0` to disable it. Preserve units such as `chase=1%`. The runner always forces Shadow, honors `stopAfterTrade` when present and rejects execution-mode overrides.

Older INIs default to a 60-second cooldown after a loss and zero after a profit. Compare the earlier behavior with `--variant previous:cooldownLoss=0,cooldownWin=0`.

## Read the results

The terminal prints mean, median and range of net USD from closed trades for each recording and variant. The output folder contains

- `summary.csv` with one row per recording and variant. Positive and negative counts refer to whole replays.
- `run.csv` with one row per timing and seed, including missed buys and outstanding shares or pending entries. Check **unfinished** before comparing results. Open positions are neither liquidated nor marked to market.
- `entry.csv` with sizing limits, requested shares, displayed ask size and filled shares for successful entries.
- `fill.csv` with individual buys, partial sales, fees and remaining shares.
- `trade.csv` with closed trades, initial stops, peak bids, gross and net results and exit reasons.
- `recordings.csv` with UTC start times in input order. Add elapsed milliseconds to the start for absolute times. Join on recording, variant, timing, seed and entry time for a specific trade.
- `variants.json` with effective automation settings. Keep it and the CSVs private. Save the commit ID alongside them when comparing builds.

## Timing and limitations

Only completed single-symbol version 2 **historical** exports are supported. [Automatic and manual recordings](../../docs/RECORDING.md) have different event timing and startup state. The runner rejects them. It uses the historical warm-up, eligible Last trades and paired synthetic bid/ask updates. It does not simulate broker routing, queue priority, halt messages or manual intervention.

Historical ticks have whole-second timestamps. Within each second the runner preserves order separately for quotes and trades and assigns them to 20 ms slots. Quotes precede trades within a slot. The controller steps when exposed, pending, signalled or at the first slot of a second with a live book. Each recording starts flat with fresh session accounting.

The default is 21 seeds per model, 42 runs per variant. Uniform seed zero evenly spaces each stream. Other uniform seeds randomize spacing. Shifted seeds also bias the two streams independently toward the start or end of a second. Every variant sees the same schedule for a given seed and model. These are sensitivity checks on one price path. Compare paired results and report the number of distinct recordings separately.
