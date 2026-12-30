"""Sets every program's Volume from the probe's loudness so they are even. python tools/level.py (run twice)."""
import re, subprocess, sys
from pathlib import Path
root = Path(__file__).resolve().parents[1]
TARGET = -18.0
out = subprocess.run([sys.executable, str(root / "tools/probe.py"), "programs"], stdout=subprocess.PIPE, cwd=root).stdout.decode(errors="replace")
db = {m.group(2).strip(): float(m.group(3)) for m in re.finditer(r"^\s*(\d+) (.{18}) +(-?[\d.]+) dB", out, re.M)}
bank = root / "src/sp_bank.h"


def fix(m):
    v = int(m.group(2)) + round(2 * (TARGET - db[m.group(1)]))
    return 'make("%s", %d,' % (m.group(1), max(20, min(100, v)))


bank.write_text(re.sub(r'make\("([^"]+)", (\d+),', fix, bank.read_text()))
vals = list(db.values())
print("before: %d programs, %.1f to %.1f dB" % (len(vals), min(vals), max(vals)))
