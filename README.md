# <img src="resources/stonker.png" width="48" height="48" align="absmiddle" alt=""> stonker

A keyboard-first trading app for Windows, built in C++ with Win32. It connects to Interactive Brokers through Trader Workstation (TWS) or IB Gateway.

## Features

- **Custom hotkeys** for buying by dollar amount or share count, scaling out of positions and cancelling orders.
- **Order ticket** with bid and ask prices, configurable limit offsets and exchange routing. Supports whole-share US stock orders during regular and extended hours.
- **Portfolio and order history** with fills, fees, P&L and halt status.
- **Pullback automation** with optional breakout print confirmation, risk limits, partial exits and trailing stops. You can monitor one ticker while trading another manually.
- **Market recording** for up to three tickers, historical tick downloads and automatic recordings of every automation session.
- **Scanner** with HOD countdowns, per-ticker results and [Shadow trade history](docs/SCANNER.md).

## Getting started

On 64-bit Windows, add [Zig 0.14.1](https://ziglang.org/download/) to your `PATH`. Build from the project root in PowerShell.

```powershell
.\build.cmd
.\stonker.exe
```

Sign in to TWS or IB Gateway on the same computer and [enable API access](docs/GUIDE.md#first-run). stonker starts in Paper mode. Press **F1**, type a ticker and hit **Enter**.

**Shadow mode applies only to automation.** Manual orders go to the connected account. Automated stops run locally and require stonker to stay connected.

## Documentation

[User guide](docs/GUIDE.md) · [Automation](docs/AUTOMATION.md) · [Market recording](docs/RECORDING.md) · [Offline replay](tools/replay/README.md) · [Feature ideas and replay findings](docs/IDEAS.md) · [Changelog](CHANGELOG.md)
