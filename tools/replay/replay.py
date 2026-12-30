"""Batch replay of historical stonker ZIPs or directories. Standard library only."""
import argparse
import csv
import json
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import zipfile
from collections import defaultdict
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BINARY = ROOT / "build" / ("replay.exe" if sys.platform == "win32" else "replay")
COMMON = "recording symbol variant timing seed"
HEADERS = {
    "entry": COMMON + " entry_ms limit by_risk by_value requested displayed filled",
    "fill": COMMON + " entry_ms fill_ms side shares price fee remaining",
    "run": COMMON + " closed_net trades missed_buys open_shares pending_buy active",
    "trade": COMMON + " entry_ms exit_ms shares entry_price initial_stop peak_bid gross fees net exit_reason",
    "recordings": "recording symbol start_utc",
    "summary": "recording symbol variant runs trades positive negative no_fills unfinished mean median min max",
}


def read_settings(path, overrides):
    # Only automation fields go to the runner. Never copy the original INI.
    base = {}
    for line in path.read_bytes().splitlines():
        key, sep, value = line.strip().partition(b"=")
        if not (key.startswith(b"auto.") or key == b"stopAfterTrade"):
            continue
        name = key.decode("ascii").removeprefix("auto.")
        if not sep or name in base or not re.fullmatch(r"[A-Za-z][A-Za-z0-9]*", name):
            raise ValueError(f"invalid or duplicate setting {name}")
        base[name] = value.decode("ascii").strip()
    if "mode" not in base:
        raise ValueError("expected stonker.ini with auto.* settings")
    base["mode"] = "0"
    base.setdefault("stopAfterTrade", "0")
    # Older INIs inherit the same defaults as the Automation window.
    base.setdefault("cooldownLoss", "60")
    base.setdefault("cooldownWin", "0")
    base.setdefault("stopRun", "0")
    base.setdefault("minPrint", "0")
    base.setdefault("floorStart", "0")
    base.setdefault("floorGap", "1.5")
    configs = {"base": base}
    for spec in overrides:
        label, _, changes = spec.partition(":")
        if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_-]*", label) or label in configs:
            raise ValueError(f"invalid or duplicate variant {label}")
        updated = {}
        for change in changes.split(","):
            key, sep, value = change.partition("=")
            if not sep or key not in base or key in updated or key == "mode":
                raise ValueError(f"invalid override {key}")
            updated[key] = value
        configs[label] = base | updated
    for cfg in configs.values():
        if any(not re.fullmatch(r"[0-9.+eE%-]+", v) for v in cfg.values()):
            raise ValueError("settings must use numeric values, optionally ending in %")
    return configs


def inputs(path, work):
    if path.is_dir():
        return path / "session.txt", path / "market.tsv"
    # Read only the two expected siblings. Never extract archive paths.
    with zipfile.ZipFile(path) as archive:
        names = archive.namelist()
        sessions = [n for n in names if n.split("/")[-1] == "session.txt"]
        if len(sessions) != 1:
            raise ValueError(f"{path}: expected exactly one session.txt")
        prefix = sessions[0][:-len("session.txt")]
        for name in ("session.txt", "market.tsv"):
            if names.count(prefix + name) != 1:
                raise ValueError(f"{path}: expected one {name} next to session.txt")
            with archive.open(prefix + name) as src, (work / name).open("wb") as dest:
                shutil.copyfileobj(src, dest)
    return work / "session.txt", work / "market.tsv"


def replay(path, work, settings, seeds):
    session, market = inputs(path, work)
    meta = dict(line.split("=", 1) for line in session.read_text(encoding="utf-8-sig").splitlines()
                if "=" in line)
    symbol = meta["symbols"]
    if (meta.get("version") != "2" or meta.get("mode") != "historical"
            or meta.get("synthetic_l1") != "1" or not re.fullmatch(r"[A-Za-z0-9. -]+", symbol)
            or not meta.get("end", "").startswith("Saved historical data")):
        raise ValueError(f"{path}: expected a complete, single-symbol historical session")
    start, end = int(meta["start_utc_us"]), int(meta["end_exclusive_utc_us"])
    if start % 1000000 or end % 1000000 or not 0 < end-start <= 86400*1000000:
        raise ValueError("invalid session interval")
    start //= 1000000
    counts = [int(meta[k]) for k in ("events", "quotes", "trades")]
    args = [BINARY, symbol, start, end//1000000-start, seeds, *counts, settings]
    with market.open("rb") as data:
        result = subprocess.run(list(map(str, args)), stdin=data, stdout=subprocess.PIPE,
                                text=True, check=True)
    return symbol, datetime.fromtimestamp(start, timezone.utc).isoformat(), result.stdout


def batch(args, work):
    configs = read_settings(args.ini, args.variant)
    settings = work / "variants.txt"
    settings.write_text("".join(" ".join(f"{k}={v}" for k, v in cfg.items()) + "\n"
                                for cfg in configs.values()), encoding="ascii")
    labels = list(configs)
    tables = {name: [] for name in HEADERS}
    for index, path in enumerate(args.recordings, 1):
        symbol, start, output = replay(path, work, settings, args.seeds)
        groups = defaultdict(list)
        for kind, variant, *values in csv.reader(output.splitlines()):
            label = labels[int(variant)]
            tables[kind].append([index, symbol, label, *values])
            if kind == "run":
                groups[label].append(values)
        print(f"{index} {symbol} {start}")
        for label in labels:
            rows = groups[label]
            if len(rows) != 2*args.seeds:
                raise ValueError("incomplete runner output")
            net = [float(r[2]) for r in rows]
            unfinished = sum(bool(int(r[5]) or int(r[6])) for r in rows)
            totals = [statistics.mean(net), statistics.median(net), min(net), max(net)]
            tables["summary"].append([
                index, symbol, label, len(rows), sum(int(r[3]) for r in rows),
                sum(n > 0 for n in net), sum(n < 0 for n in net),
                sum(int(r[3]) == int(r[5]) == 0 for r in rows), unfinished,
                *[round(n, 6) for n in totals]])
            print(f"  {label}: mean {totals[0]:.2f}, median {totals[1]:.2f}, "
                  f"range {totals[2]:.2f} to {totals[3]:.2f}, unfinished {unfinished}")
        tables["recordings"].append([index, symbol, start])
    args.out.mkdir(parents=True, exist_ok=False)
    for kind, header in HEADERS.items():
        with (args.out / (kind + ".csv")).open("w", newline="", encoding="utf-8") as f:
            writer = csv.writer(f)
            writer.writerow(header.split())
            writer.writerows(tables[kind])
    (args.out / "variants.json").write_text(json.dumps(configs, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("recordings", type=Path, nargs="+")
    parser.add_argument("--ini", type=Path, required=True, help="complete stonker.ini")
    parser.add_argument("--out", type=Path, required=True, help="new output directory")
    parser.add_argument("--seeds", type=int, default=21, help="runs per timing model (default 21)")
    parser.add_argument("--variant", action="append", default=[], metavar="NAME:FIELD=VALUE,...")
    args = parser.parse_args()
    if args.seeds <= 0 or args.out.exists():
        parser.error("use a positive seed count and a new output directory")
    if not BINARY.is_file():
        parser.error(f"build {BINARY} first (see tools/replay/README.md)")
    try:
        with tempfile.TemporaryDirectory() as tmp:
            batch(args, Path(tmp))
    except (ValueError, KeyError, OSError, zipfile.BadZipFile, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"Replay failed: {exc}\n")


if __name__ == "__main__":
    main()
