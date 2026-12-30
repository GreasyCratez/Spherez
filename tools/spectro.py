"""Spectrograms of build/demos/*.wav into build/demos/spectra.png. python tools/spectro.py"""
import wave
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
d = Path(__file__).resolve().parents[1] / "build" / "demos"
rows = []
for f in sorted(d.glob("*.wav")):
    with wave.open(str(f)) as w:
        x = np.frombuffer(w.readframes(w.getnframes()), "<i2").reshape(-1, 2).mean(1) / 32768.0
    n, W = 4096, 1200
    pos = np.linspace(0, max(1, len(x) - n - 1), W).astype(int)
    s = np.abs(np.fft.rfft(np.stack([x[p:p + n] for p in pos]) * np.hanning(n), axis=1)) / (n / 4)
    db = 20 * np.log10(s + 1e-7)
    freqs = np.geomspace(30, 20000, 200)[::-1]
    idx = np.clip((freqs / 44100 * n).astype(int), 0, n // 2)
    img = np.clip((db[:, idx].T + 90) / 80 * 255, 0, 255).astype(np.uint8)
    im = Image.fromarray(img, "L").convert("RGB")
    ImageDraw.Draw(im).text((6, 4), "%s  peak %.2f" % (f.stem, np.abs(x).max()), fill=(255, 220, 0))
    rows.append(im)
out = Image.new("RGB", (1200, 204 * len(rows)), (255, 0, 0))
for i, im in enumerate(rows):
    out.paste(im, (0, 204 * i))
out.save(d / "spectra.png")
