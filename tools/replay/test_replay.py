"""Synthetic end-to-end test. Run after building the replay executable."""
import csv
import json
import struct
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

SCRIPT = Path(__file__).with_name("replay.py")
START = 1735826400
SETTINGS = """
mode=1 period=1 run=3 look=60 minBars=1 maxBars=4 depth=50 trigger=0
buffer=1 chase=3 watchSeconds=0 macd=0 signal=0 rising=0 vwap=0 ema=0
hod=5 spread=0.5 fading=0 volume=0 room=0 round=0 size=0 risk=20
shares=1000 value=2400 stop=1 distance=5 loss=100 slip=3 age=2500
wait=1500 target=1 trim=50 be=1 trail=1 cross=0 maxTime=0 stall=30
progress=0.25 spreadCents=1 feeCents=0.5 feeMin=0 shadowBook=1
shadowDelay=100 shadowSlip=0 trailPeriod=0 chopMode=0 chop=30 chopBars=12
"""


def varint(n):
    return bytes([n]) if n < 128 else bytes([128 | (n & 127)]) + varint(n >> 7)


def field(key, value):
    if isinstance(value, int):
        return varint(key * 8) + varint(value)
    if isinstance(value, float):
        return varint(key * 8 + 1) + struct.pack("<d", value)
    return varint(key * 8 + 2) + varint(len(value)) + value


def bar(offset, *prices):
    data = field(1, str(START-offset).encode())
    data += b"".join(field(j, float(x)) for j, x in enumerate(prices, 2))
    return field(2, data + field(6, b"100") + field(7, b"4.5"))


def fixture(folder, close=True):
    rows = ["seq\telapsed_us\tsymbol\tstream\tmessage_id\tprotobuf_hex"]

    def emit(sec, stream, msg, req, body):
        raw = field(1, req) + body
        rows.append(f"{len(rows)}\t{sec*1000000}\tABC\t{stream}\t{msg}\t{raw.hex()}")

    emit(0, "contract", 10, 1, field(3, field(2, b"0.01")))
    emit(0, "1min", 17, 2, bar(120, 4, 4.3, 4, 4.2))
    emit(0, "5sec", 17, 3, bar(60, 4.4, 4.5, 4.4, 4.5) + bar(30, 4.5, 5.02, 4.5, 4.98)
         + bar(20, 4.98, 4.99, 4.88, 4.9) + bar(10, 4.9, 4.93, 4.84, 4.86))
    for second, bid in enumerate([4.93, 4.80] if close else [4.93]):
        for side in (1, 2):
            emit(second, "l1", 1, 4, field(2, side) + field(3, bid + (side-1)*.01) + field(4, b"50"))
        if second == 0:
            tick = field(1, START) + field(3, 4.94) + field(4, b"50")
            emit(0, "last", 99, 5, field(2, 1) + field(3, tick))
    (folder / "market.tsv").write_text("\n".join(rows) + "\n")
    (folder / "session.txt").write_text(
        f"version=2\nmode=historical\nsynthetic_l1=1\nsymbols=ABC\nstart_utc_us={START*1000000}\n"
        f"end_exclusive_utc_us={(START+3)*1000000}\nevents={len(rows)-1}\nquotes={1+int(close)}\n"
        "trades=1\nend=Saved historical data for ABC\n")


class Replay(unittest.TestCase):
    def test_batch(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            ini = root / "test.ini"
            ini.write_text("[stonker]\n" + "".join(f"auto.{x}\n" for x in SETTINGS.split()))
            fixture(root)
            archive = root / "input.zip"
            with zipfile.ZipFile(archive, "w") as z:
                for name in ("session.txt", "market.tsv"):
                    z.write(root / name, "nested/" + name)
            fixture(root, close=False)
            out = root / "result"
            cmd = [sys.executable, str(SCRIPT), "--ini", str(ini), "--out", str(out), "--seeds", "1"]
            subprocess.run(cmd + ["--variant", "skip:run=100", str(archive), str(root)], check=True)
            with (out / "run.csv").open() as f:
                runs = list(csv.DictReader(f))
            with (out / "fill.csv").open() as f:
                fills = list(csv.DictReader(f))
            self.assertEqual([(row["side"], float(row["price"])) for row in fills[:2]],
                             [("buy", 4.94), ("sell", 4.80)])
            self.assertEqual(len(runs), 8)
            self.assertEqual(runs[0]["timing"], "uniform")
            self.assertAlmostEqual(float(runs[0]["closed_net"]), -7.50)
            self.assertEqual(runs[1]["trades"], "0")
            self.assertEqual(runs[4]["open_shares"], "50")
            self.assertEqual(runs[4]["closed_net"], "0")
            self.assertEqual(json.loads((out / "variants.json").read_text())["base"]["mode"], "0")
            for opts in (["--variant", "bad:mode=1"], ["--variant", "bad:unknown=1"], []):
                if not opts:
                    (root / "market.tsv").write_text("truncated\n")
                result = subprocess.run(cmd + ["--out", str(root / "bad")] + opts + [str(root)],
                                        capture_output=True)
                self.assertNotEqual(result.returncode, 0)
                self.assertFalse((root / "bad").exists())


if __name__ == "__main__":
    unittest.main()
