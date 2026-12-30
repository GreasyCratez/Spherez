"""Reference picture beside our page 1, same height:  python tools/compare.py <reference.png> <out.png>"""
import sys
from pathlib import Path

from PIL import Image

root = Path(__file__).resolve().parents[1]
ref = Image.open(sys.argv[1]).convert("RGB")
ours = Image.open(root / "docs/skin-preview/01-SPHERE.png").convert("RGB")
H = ours.height
ref = ref.resize((round(ref.width * H / ref.height), H), Image.LANCZOS)
sheet = Image.new("RGB", (ref.width + 16 + ours.width, H), (255, 255, 255))
sheet.paste(ref, (0, 0))
sheet.paste(ours, (ref.width + 16, 0))
Path(sys.argv[2]).parent.mkdir(parents=True, exist_ok=True)
sheet.save(sys.argv[2])
