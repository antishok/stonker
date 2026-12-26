# Working on stonker

stonker is a native Windows C++17 trading client for Interactive Brokers. Start with the [user guide](docs/GUIDE.md), [automation rules](docs/AUTOMATION.md) or [recording format](docs/RECORDING.md) for the area you are changing.

## Keep the project history useful

- Whenever you suggest a feature, strategy experiment or settings change, update [docs/IDEAS.md](docs/IDEAS.md) in the same task, even for an analysis-only request. Update the existing entry when possible. Record the rationale, status, evidence and what to test next. Follow an explicit request to leave the repo untouched.
- Keep experimental changes in a separate replay build until implementation is requested. A simulation or documentation update alone needs no version bump, binary or release package.
- When an idea ships, record its version in the ideas list, document behavior in the relevant guide and put release notes in [CHANGELOG.md](CHANGELOG.md). Keep [README.md](README.md) short.
- This repository is public. Keep account identifiers, personal settings, logs, recordings, order history and local risk state out of Git and release archives. Use synthetic fixtures and aggregate simulation findings.
- When recommending settings, use the actual window, tab and control label, for example **Automation → Exit → Trailing candles**. Include the old and proposed values.

## Where changes belong

- `src/automation/strategy.hpp` builds bars, checks entries and sizes orders. `controller.hpp` handles timing, orders, stops, Shadow fills and recovery. Check `performance.hpp` for accounting.
- For a setting, check `src/automation/settings.hpp`, automation persistence in `src/ui/automation.cpp`, the groups in `src/ui/automation_layout.hpp`, UI controls and help. Preserve old settings and units. Test round trips for cents vs percent.
- `src/trading/` owns the engine and worker. Keep broker work off the Win32 UI thread. `src/ibkr/` handles the connection, wire messages and clock.
- Automation follows its original contract even when the main ticket changes. Use `autoMarket()` for its prices and feed IDs. Keep automatic capture in `src/recording/` independent of the manual recorder.
- Preserve the distinction between stopping entries and managing an open position. Stops run locally. A recording failure must not interrupt position management.

## Build and test

Run from the project root on 64-bit Windows with Zig 0.14.1 on PATH.

```powershell
.\build.cmd
.\tests\run.cmd
```

The test script builds and runs each `tests/*_tests.cpp`. Add regression cases beside the affected behavior. For a quick portable check on Linux, run a suite from a clean scratch directory, for example

```sh
root="$PWD"
tmp="$(mktemp -d)"
g++ -std=c++17 -pthread -I"$root/src" "$root/tests/automation_tests.cpp" -o "$tmp/automation_tests" &&
  (cd "$tmp" && ./automation_tests)
```

Report which suites passed, what failed and whether Windows UI or broker behavior remains unverified. Give the maintainer a short manual test with the exact controls, expected result and relevant log or recording fields.

- For order changes cover partial fills, late or duplicate messages, rejected orders, stale quotes, halts and disconnects. Check fees, remaining shares, stop priority and the loss ledger.
- For recording changes start Shadow on A, switch the main ticket to B and verify A keeps recording. Check that **Stop buying** continues capture while shares remain and that the session closes cleanly.
- Use synthetic feeds or offline replay for automated tests. Shadow applies only to automation. Manual orders still reach the connected account. Never send live orders as a test.

## Compare strategies

1. Identify the source version, settings and recording window. Prefer a complete session folder. Read `session.txt` for timing, activation settings, coverage and completion. Use `market.tsv` for market events and `automation.tsv` when available to check decisions and fills.
2. Run the unchanged controller first with simulated time and an in-memory transport. Rebuild indicators from warm-up bars and eligible trades. Preserve recorded quote ages and contract identity. For historical exports use [tools/replay](tools/replay/README.md). Rebuild it after header changes, run its synthetic test and check unfinished runs before reporting closed P&L.
3. For historical data preserve order within each stream and vary the unknown ordering within a second. Pair baseline and candidate on identical inputs and seeds. Count independent recordings separately from timing variations.
4. Check partial fills, misses, fees and open positions at the end. Compare net P&L by ticker, downside and outlier dependence. Report assumptions and limitations. Keep simulated results distinct from broker executions.

## Release workflow

For an app release, change the version macros in `resources/stonker.rc`. The UI reads the executable resource through `src/ui/version.hpp`. Build and test, verify the embedded version, and package `stonker-<version>-win64.zip` with the executable, matching sources, resources, tests, build script, docs and executable checksum. Exclude build intermediates. Keep the corresponding source commit in `antishok/stonker`.
