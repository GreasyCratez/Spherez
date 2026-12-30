"""Build the engine probe and run it:  python tools/probe.py [all|core|programs|demos]"""
import os, subprocess, sys
from pathlib import Path
root = Path(__file__).resolve().parents[1]
sdk = Path(os.environ.get("MPC_SDK", root.parents[1])).resolve()
sys.path.insert(0, str(sdk / "tools"))
from build import find_zig
os.chdir(root)
Path("build/demos").mkdir(parents=True, exist_ok=True)
exe = root / "build" / ("probe" + (".exe" if os.name == "nt" else ""))
subprocess.run(find_zig(None) + ["c++", "-std=c++17", "-O2", "-I" + str(sdk / "framework"), "-o", str(exe), "tests/probe.cpp"], check=True)
sys.exit(subprocess.run([str(exe)] + (sys.argv[1:] or ["all"])).returncode)
