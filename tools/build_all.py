"""Spherez: probe -> native -> skin -> tile -> native + arm32 + arm64 -> host_sim -> preset report -> previews.
    python tools/build_all.py
Needs SDK 1.2, Pillow, NumPy, Zig. The SDK keeps skins/ as written (there is no ui.json)."""
import os
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
sdk = Path(os.environ.get("MPC_SDK", root.parents[1])).resolve()
os.chdir(root)
env = dict(os.environ, PYTHONUTF8="1")
ext = ".exe" if os.name == "nt" else ""
dll = "build/native/spherez." + ("dll" if ext else "so")


def run(*args, extra=None):
    print(">", *args, flush=True)
    subprocess.run(args, check=True, env=dict(env, **(extra or {})))


here = {"MPC_PLUGIN_FOLDER": str(root)}
build = str(sdk / "tools/build.py")
run(sys.executable, "tools/probe.py", "all", extra=here)
run(sys.executable, build, str(root), "--target", "native")
run(sys.executable, "tools/make_skin.py")
run(sys.executable, str(sdk / "tools/make_tile.py"), str(root), "--background", "build/tile_art.png", "--dim", "0.1", "--blur", "0",
    "--accent", "#c49b54", "--preview", "build/grid.png")
run(sys.executable, build, str(root))
run(str(sdk / ".sdk-tools" / ("host_sim" + ext)), dll, "test", "--wav", "build/test.wav", extra=here)
run(str(sdk / ".sdk-tools" / ("preset_report_check" + ext)), dll, extra=here)
run(sys.executable, str(sdk / "tools/preview_ui.py"), str(root))
