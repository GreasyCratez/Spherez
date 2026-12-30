"""Writes the two example files in Content/Waves (our own signals, made here). python tools/make_waves.py"""
import math, random, struct, wave
from pathlib import Path
out = Path(__file__).resolve().parents[1] / "Content" / "Waves"
out.mkdir(parents=True, exist_ok=True)
SR, N = 44100, 110592


def write(name, f):
    with wave.open(str(out / name), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, f(i))) * 30000)) for i in range(N)))


# a low note (period 512 samples) whose formant climbs: each slice is a different, clean wave
def vowel_climb(i):
    t = (i % 512) / 512.0
    f = 2 + 14 * (i / N)
    return 0.55 * math.sin(2 * math.pi * t) + 0.45 * math.sin(2 * math.pi * f * t) * (1 - t) ** 2


rnd = random.Random(7)
grid = [rnd.uniform(-1, 1) for _ in range(64)]


def bell_drift(i):
    p = i / 512.0
    k = i / N
    v = math.sin(2 * math.pi * p + (1 + 3 * k) * math.sin(2 * math.pi * p * 3.01))
    return 0.8 * v * (1 - 0.3 * k) + 0.08 * grid[(i // 8) % 64] * k


write("Vowel Climb.wav", vowel_climb)
write("Bell Drift.wav", bell_drift)
