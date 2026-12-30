"""Spherez skin: a matte black circuit-board faceplate with silver rails, after modular navigator hardware; our own
drawing (tools/panel.py).  python tools/make_skin.py [build/params.json] [skins]
Writes skins/ (TUI.json, Q-Links.json, PNGs), docs/skin-preview/ and build/tile_art.png. Needs Pillow and NumPy."""
import json
import math
import os
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw

here = Path(__file__).resolve().parent
root = here.parent
sdk = Path(os.getenv("MPC_SDK", here.parents[2]))
sys.path.insert(0, str(sdk / "tools"))
sys.path.insert(0, str(here))
from gen_ui import Obj, obj, entry, component_definition as comp, action, button_data, knob_filmstrip_data, \
    overlay_component, knob_overlay_data, dump_json
import gc_mark
import panel as art
from panel import WHITE, OCHRE, LILAC, ORANGE, PINK, CYAN, ICE, INK

import numpy as np
W, H, FRAMES = 1280, 628, 101
params_path = Path(sys.argv[1] if len(sys.argv) > 1 else root / "build/params.json")
out = Path(sys.argv[2] if len(sys.argv) > 2 else root / "skins")
preview = root / "docs/skin-preview"
out.mkdir(parents=True, exist_ok=True)
preview.mkdir(parents=True, exist_ok=True)
for old in preview.glob("*.png"):
    old.unlink()
P = json.loads(params_path.read_text(encoding="utf8"))["params"]
ID = {p["name"]: p["index"] for p in P}
KNOB, PITCH, CELL, TOP = 72, 138, 136, 44


def handle(i):
    return "Parameter %d" % i


def rect(*v):
    return " ".join(str(int(round(x))) for x in v)


def argb(c):
    return "ff%02x%02x%02x" % tuple(c[:3])


assets, defs, tabs, links, touch, mapped_on = {}, {}, [], [], [], {}
defs["knob overlay"] = overlay_component("KnobOverlay", knob_overlay_data(False), "ff0c0c0e")
defs["bipolar overlay"] = overlay_component("KnobOverlay", knob_overlay_data(True), "ff0c0c0e")


def asset(name, make):
    if name not in assets:
        assets[name] = make()
    return name


def norm(i):
    return float(P[i]["default"])


def shown(i):
    p = P[i]
    if p["name"].endswith(" Level") or p["name"] in ("Volume", "Space Size"):
        return p["display"] + " %"
    return p["display"]


assets["knob.png"] = art.encoder_strip(KNOB)
BOARD = art.board(W, H)


def text_style(size, colour):
    return obj(("version", 1), ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(size)))),
               ("colour", argb(colour)), ("justification", "horizontallyCentred verticallyCentred"), ("case", "Original"))


def lamp_on(d, c):
    return art.lamp_button(d, c, True)


# ---- page building -----------------------------------------------------------------------------------------------------
class Page:
    def __init__(self, name):
        self.name = name
        self.bg = BOARD.copy()                  # print and hardware
        self.fg = Image.new("RGBA", (W, H))     # what the controls draw, for the previews
        self.kids, self.groups, self.boxes = [], [], []

    def place(self, name, key, i, x, y, w, h, accepts="Yes", invalid="Hide"):
        self.kids.append(entry(name, key, obj(("version", 1), ("handleName", "Data")), rect(x, y, w, h), accepts, invalid, "Always",
                               remap=[("Data", handle(i))]))

    def frame(self, x, y, w, h, title):
        """A Q-Link column: a printed white outline with its name in a tag on the top line."""
        art.box(self.bg, x, y, w, h, 14, None, (206, 206, 200), 2)
        tw = art.font(20).getlength(title) + 22
        art.box(self.bg, x + w / 2 - tw / 2, y - 11, tw, 22, 11, WHITE)
        art.text(self.bg, x + w / 2, y, title, 20, INK)
        self.boxes.append(rect(x - 1, y - 1, w + 2, h + 2))

    def knob(self, pname, label, x, y, w):
        i = ID[pname]
        two_way = pname.endswith((" Pan", " Amount", " Fine", " Trim", " Transpose")) or pname in ("Octave", "Transpose")
        over = "bipolar overlay" if two_way else "knob overlay"
        key = "knob %d %s" % (w, over)
        pw = min(w - 10, 140)
        if key not in defs:
            acts = [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", over),
                    action("Enter Pressed", "Show Overlay", "Data", over)]
            defs[key] = comp(acts, [
                entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "14ffffff"), ("outlineColour", argb(OCHRE)),
                      ("backgroundInset", 1.), ("outlineThickness", 2.)), rect(0, 0, w, CELL), "No", "Show", "WhenFocussed"),
                entry("knob", "Knob", knob_filmstrip_data("knob.png", FRAMES), rect((w - KNOB) // 2, 26, KNOB, KNOB), "No", "Show", "Always"),
                entry("value", "Label", obj(("version", 1), ("textStyle", text_style(25, INK)), ("type", "Value"), ("handleName", "Data")),
                      rect((w - pw) // 2, 102, pw, 29), "No", "Show", "Always")], "00000000")
        self.place(P[i]["name"], key, i, x, y, w, CELL)
        touch.append((self.name, pname, x, y, w, CELL))
        art.text(self.bg, x + w / 2, y + 14, label, 22)
        pw = min(w - 10, 140)
        art.box(self.bg, x + (w - pw) // 2, y + 103, pw, 27, 13.5, OCHRE)
        f = int(round(norm(i) * (FRAMES - 1)))
        self.fg.alpha_composite(assets["knob.png"].crop((0, f * KNOB, KNOB, (f + 1) * KNOB)), (int(x + (w - KNOB) // 2), int(y + 26)))
        art.text(self.fg, x + w / 2, y + 117, shown(i), 22, INK)

    def column(self, x, w, title, col, top=TOP, extra=0):
        """A Q-Link column of up to four knobs: [(param, label), ...]; extra = cells added below by the caller."""
        ids = []
        for r, (pname, label) in enumerate(col):
            self.knob(pname, label, x + 7, top + r * PITCH, w - 14)
            ids.append(ID[pname])
        self.groups.append(ids)
        self.frame(x, top - 8, w, PITCH * (len(col) + extra - 1) + CELL + 16, title)

    def button(self, pname, key, on, off, x, y):
        i = ID[pname]
        a, b = asset("btn_%s_on.png" % key, on), asset("btn_%s_off.png" % key, off)
        w, h = assets[a].size
        self.kids.append(entry(pname, "Button", button_data(a, b, 1, 1), rect(x, y, w, h), "Yes", "Hide", "Always",
                               remap=[("Data", handle(i))]))
        touch.append((self.name, pname, x, y, w, h))
        self.fg.alpha_composite(assets[a if norm(i) >= 0.5 else b], (int(x), int(y)))

    def key(self, pname, x, y, colour=PINK, size=68):
        """A one-shot or two-state round lit key."""
        key = "%d_%d%d%d" % ((size,) + colour)
        self.button(pname, key, lambda: art.lamp_button(size, colour, True), lambda: art.lamp_button(size, tuple(int(v * 0.8) for v in colour), False),
                    x - size / 2, y - size / 2)

    def pink(self, pname, x, y, size=68):
        """A one-shot key: pink and lit all the time, as on the hardware."""
        self.button(pname, "shot%d" % size, lambda: art.lamp_button(size, (255, 188, 220), True), lambda: art.lamp_button(size, PINK, True),
                    x - size / 2, y - size / 2)

    def picture(self, pname, file, frames, x, y):
        i = ID[pname]
        im = assets[file]
        w, h = im.width, im.height // frames
        self.kids.append(entry(file, "Image", Obj([("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", file),
                         ("numFrames", frames), ("handleName", "Data")]), rect(x, y, w, h), "No", "Show", "Always", remap=[("Data", handle(i))]))
        f = int(round(norm(i) * (frames - 1)))
        self.fg.alpha_composite(im.crop((0, f * h, w, (f + 1) * h)), (int(x), int(y)))

    def value_text(self, pname, x, y, w, h, size, colour=ICE):
        key = "text %d %d %d" % (w, h, size)
        if key not in defs:
            defs[key] = comp([], [entry("value", "Label", obj(("version", 1), ("textStyle", text_style(size, colour)), ("type", "Value"),
                        ("handleName", "Data")), rect(0, 0, w, h), "No", "Show", "Always")], "00000000", ignore_mouse=True)
        self.place(pname + " text", key, ID[pname], x, y, w, h, "No", "Show")
        art.text(self.fg, x + w / 2, y + h / 2, shown(ID[pname]), int(size / 1.3), colour)

    def xypad(self, name, ix, iy, puck, x, y, w, h, dot=None):
        self.kids.append(entry(name, "XYPad", obj(("version", 1), ("xPositionHandle", handle(ix)), ("yPositionHandle", handle(iy)),
                         ("image", puck)), rect(x, y, w, h), "No", "Show", "Always"))
        if dot is not None:
            im = assets[puck]
            self.fg.alpha_composite(im, (int(x + dot[0] * w - im.width / 2), int(y + dot[1] * h - im.height / 2)))

    def voice_fader(self, a, x, y, h):
        """A display-only copy of a voice's slim slider, following its level."""
        art.slot(self.bg, x, y, h)
        asset("fader_%d.png" % h, lambda: art.fader_strip(h))
        self.picture(a + " Level", "fader_%d.png" % h, 41, x - 14, y)

    def lamp(self, pname, letter, x, y, size=54):
        """A lit round button that shows a switch (not a control)."""
        def strip():
            s = Image.new("RGBA", (size, size * 2))
            s.paste(art.lamp_button(size, ICE, False), (0, 0))
            s.paste(art.lamp_button(size, ICE, True), (0, size))
            return s
        asset("lamp_%d.png" % size, strip)
        self.picture(pname, "lamp_%d.png" % size, 2, x - size / 2, y - size / 2)

    def led_follow(self, pname, name, frames, x, y, size, colour, level, white=False):
        """A ring LED whose brightness is `level(frame / (frames - 1))`."""
        def strip():
            s = Image.new("RGBA", (size, size * frames))
            for f in range(frames):
                b, hot = level(f / (frames - 1))
                s.paste(art.led(size, WHITE if hot else colour, b, white and hot), (0, f * size))
            return s
        asset(name, strip)
        self.picture(pname, name, frames, x - size / 2, y - size / 2)

    def finish(self, fn, sub):
        num = len(tabs)
        file = "page_%d.png" % num
        assets[file] = self.bg.convert("RGB")
        tabs.append(obj(("version", 1), ("tabName", self.name), ("fnKeyIndex", fn), ("fnKeySubIndex", sub),
                        ("componentDefinition", comp([], self.kids, "ff0c0c0e", bg_image=file)), ("qlinkBoundsData", self.boxes)))
        q = {13 + c - 4 * r: v for c, col in enumerate(self.groups) for r, v in enumerate(col)}
        qm = Obj(("Q-Link %d" % n, q.get(n, -1)) for n in range(1, 17))
        mapped_on[self.name] = {P[v]["name"] for v in q.values()}
        links.append((obj(("Tab", fn + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", qm)), qm))
        im = self.bg.copy()
        im.alpha_composite(self.fg)
        im.convert("RGB").save(preview / ("%02d-%s.png" % (num + 1, self.name)))
        d = ImageDraw.Draw(im)
        for b in self.boxes:
            x, y, w, h = map(int, b.split())
            d.rounded_rectangle((x, y, x + w, y + h), 14, outline=(60, 255, 120), width=2)
        im.convert("RGB").save(preview / ("%02d-%s (Q-Link frames).png" % (num + 1, self.name)))


def jack_on(img, x, y, size=50, blob=None):
    if blob:
        art.disc(img, x, y, size * 0.66, blob)
    art.over(img, art.jack(size), x - size / 2, y - size / 2)


# ---- SPHERE: the navigator in the middle, two Q-Link columns each side -----------------------------------------------------
pg = Page("SPHERE")
COLS = (6, 172, 944, 1110)
CW = 164
CX, CY, R = 640, 404, 172
for x, title, col in (
        (COLS[0], "NAVIGATE", [("Browse", "BROWSE"), ("Depth", "DEPTH"), ("Latitude", "LATITUDE"), ("Longitude", "LONGITUDE")]),
        (COLS[1], "SPHERE", [("Sphere", "SPHERE"), ("WT Spread", "WT SPREAD"), ("Disperse", "DISPERSE"), ("Pattern", "PATTERN")]),
        (COLS[2], "CHORD", [("Spread", "CHORD SPREAD"), ("Octave", "OCTAVE"), ("Scale", "SCALE"), ("MIDI Mode", "MIDI MODE")]),
        (COLS[3], "OUTPUT", [("Low Pass", "LOW PASS"), ("Space", "SPACE"), ("Space Size", "SPACE SIZE"), ("Volume", "VOLUME")])):
    pg.column(x, CW, title, col)

# six voice lamps and their slim sliders, wired together; the mark sits between C and D
LX = (398, 484, 570, 710, 796, 882)
for x0, x1 in ((0, 1), (1, 2), (3, 4), (4, 5)):
    art.line(pg.bg, [(LX[x0], 62), (LX[x1], 62)])
    art.line(pg.bg, [(LX[x0], 204), (LX[x1], 204)])
for side, x in ((1, LX[2]), (-1, LX[3])):
    art.line(pg.bg, art.curve((x, 62), (x + 38 * side, 62), (CX - 34 * side, 88), (CX, 88)))
jack_on(pg.bg, 640, 102, 46)


def cyan_strip():
    s = Image.new("RGBA", (24, 48))
    s.paste(art.led(24, CYAN, 0.12), (0, 0))
    s.paste(art.led(24, CYAN, 1.0), (0, 24))
    return s


asset("cyan_led.png", cyan_strip)
for c, a in enumerate("ABCDEF"):
    x = LX[c]
    art.text(pg.bg, x, 32, a, 20)
    art.line(pg.bg, [(x, 84), (x, 100)])
    pg.lamp(a + " On", a, x, 65, 50)
    pg.voice_fader(a, x, 96, 76)
    art.line(pg.bg, [(x, 178), (x, 190)])
    # from the jack under the slider into the navigator
    ang = math.radians((214, 234, 252, 288, 306, 326)[c])
    end = (CX + R * math.cos(ang), CY + R * math.sin(ang))
    art.line(pg.bg, art.curve((x, 204), (x, 224), (end[0], end[1] - 14), end))
    jack_on(pg.bg, x, 204, 36)
    pg.picture(a + " On", "cyan_led.png", 2, x + (19 if c < 3 else -43), 176)
gc_mark.stamp(pg.bg, 596, 28, 88, WHITE + (255,))

# the wires from the columns into the ring
for y0, ang in ((340, 188), (460, 162)):
    for side in (0, 1):
        a = math.radians(ang if not side else 180 - ang)
        x0 = COLS[1] + CW if not side else COLS[2]
        end = (CX + R * math.cos(a), CY + R * math.sin(a))
        mid = 40 if not side else -40
        art.line(pg.bg, art.curve((x0, y0), (x0 + mid, y0), (end[0] - mid, end[1]), end))

# the navigator
art.disc(pg.bg, CX, CY, R, (9, 9, 11), WHITE, 2.6)
ring = Image.new("RGBA", (W * 2, H * 2))
d = ImageDraw.Draw(ring)
for a0, a1 in ((118, 242), (298, 422)):
    d.arc([(CX - 165) * 2, (CY - 165) * 2, (CX + 165) * 2, (CY + 165) * 2], a0, a1, fill=OCHRE + (255,), width=48)
pg.bg.alpha_composite(ring.resize((W, H), Image.LANCZOS))
angles = [122 + 14.5 * k for k in range(9)] + [-58 + 14.5 * k for k in range(9)]     # left arc bottom to top, then right
for n, ang in enumerate(angles):
    a = math.radians(ang)
    pg.led_follow("Browse", "browse_%d.png" % n, 28, CX + 153 * math.cos(a), CY + 153 * math.sin(a), 34, LILAC,
                  lambda v, n=n: (1.0, True) if int(round(v * 17)) == n else (0.86, False), white=True)
# the dotted equator
for k in range(41):
    t = k / 40
    art.disc(pg.bg, CX - 132 + 264 * t, CY + 44 + 42 * math.sin(math.pi * t), 2.2, OCHRE)
# six orange lamps on gold spokes, one a voice (dim when the voice is off)
for c, ang in enumerate((240, 300, 0, 60, 120, 180)):
    a = math.radians(ang)
    px, py = CX + 118 * math.cos(a), CY + 118 * math.sin(a)
    art.line(pg.bg, [(CX + 70 * math.cos(a), CY + 70 * math.sin(a)), (px, py)], OCHRE, 3)
    pg.led_follow("ABCDEF"[c] + " On", "voice_led.png", 2, px, py, 40, ORANGE, lambda v: (1.0 if v > 0.5 else 0.12, False))


def dark_ball(size):
    """The dark ball at the centre, with a small band of chrome light across it."""
    u, v = art.grid(size)
    r = np.sqrt(u * u + v * v)
    nz = np.sqrt(np.clip(1 - (r / 0.98) ** 2, 0.01, 1))
    rgb = art.shade(u, v, nz, (30, 30, 36), 0.55, 40, 0.5, 0.8)
    band = np.exp(-((v + 0.34 - 0.30 * u * u) / 0.075) ** 2) * np.clip(1 - (r / 0.9) ** 2, 0, 1)
    low = np.exp(-((v - 0.56 + 0.22 * u * u) / 0.06) ** 2) * np.clip(1 - (r / 0.9) ** 2, 0, 1)
    rgb = rgb + band[..., None] * np.array((150, 160, 188)) + low[..., None] * np.array((70, 52, 108))
    return art.finish(rgb, art.cover(r, 0.98), size, 0.0)


art.over(pg.bg, dark_ball(188), CX - 94, CY - 94)


def puck(c):
    n = 40
    im = art.lamp_button(n, ICE, True).copy()
    art.text(im, n / 2, n / 2, "ABCDEF"[c], 19, INK)
    return im


PAD = (CX - 142, CY - 142, 284, 284)
for c, a in enumerate("ABCDEF"):
    asset("puck_%d.png" % c, lambda c=c: puck(c))
    ang = c * math.pi / 3
    pg.xypad("light " + a, ID["%s Light X" % a], ID["%s Light Y" % a], "puck_%d.png" % c, *PAD,
             dot=(0.5 + 0.27 * math.cos(ang - 2), 0.5 + 0.27 * math.sin(ang - 2)))
asset("clear.png", lambda: Image.new("RGBA", (8, 8)))
pg.xypad("travel", ID["Longitude"], ID["Latitude"], "clear.png", CX - 122, CY - 122, 244, 244)
art.text(pg.bg, CX, CY + 148, "NAVIGATE", 20)

# jacks, wire globes and tags either side of the navigator, as on the board
jack_on(pg.bg, 378, 274, 48, (214, 214, 208))
art.text(pg.bg, 378, 318, "WAVE IN", 20)
jack_on(pg.bg, 390, 370, 48, OCHRE)
art.globe(pg.bg, 390, 424, 16, "depth")
pg.pink("Reset Nav", 402, 522)
art.tag(pg.bg, 402, 576, "RESET NAV", 20)
art.box(pg.bg, 874, 236, 66, 140, 33, (214, 214, 208))
art.text(pg.bg, 907, 253, "OUT", 20, INK)
jack_on(pg.bg, 907, 290, 48)
jack_on(pg.bg, 907, 345, 48)
art.globe(pg.bg, 898, 418, 16, "lat")
jack_on(pg.bg, 894, 488, 48, OCHRE)
art.globe(pg.bg, 894, 544, 16, "long")
art.text(pg.bg, CX, 591, "SPHEREZ", 28, WHITE, bold=0.8, track=3.0)
pg.finish(0, 0)

# ---- VOICES and MOVE: two voices a page, two Q-Link columns each, the voice's lamp and slider between them ------------------
PAIRS = ("AB", "CD", "EF")


def voice_middle(pg, x, a, move):
    mx = x + 320
    art.text(pg.bg, mx, 38, a, 34, bold=0.7)
    art.line(pg.bg, [(mx - 56, 96), (mx + 56, 96)])
    pg.lamp(a + " On", a, mx, 96, 64)
    art.line(pg.bg, [(mx, 128), (mx, 150)])
    pg.voice_fader(a, mx, 148, 250)
    art.line(pg.bg, [(mx, 402), (mx, 438)])
    for s in (-1, 1):
        art.line(pg.bg, art.curve((mx, 418), (mx, 446), (mx + s * 40, 430), (mx + s * 40, 462)))
        jack_on(pg.bg, mx + s * 40, 482, 50)
    if move:
        art.tag(pg.bg, mx, 524, "LFO > VCA", 20, WHITE)

        def strip():
            s = Image.new("RGBA", (44, 88))
            s.paste(art.led(44, CYAN, 0.15), (0, 0))
            s.paste(art.led(44, CYAN, 1.0), (0, 44))
            return s
        asset("vca_led.png", strip)
        pg.picture(a + " LFO VCA", "vca_led.png", 2, mx + 20, 16)
    else:
        art.tag(pg.bg, mx, 524, "LEVEL", 20)
    gc_mark.stamp(pg.bg, mx - 46, 568, 92, WHITE + (255,))


for sub, letters in enumerate(PAIRS):
    pg = Page("VOICES %s %s" % tuple(letters))
    for n, a in enumerate(letters):
        x = n * 640
        pg.column(x + 8, 240, "VOICE " + a, [(a + " Level", "LEVEL"), (a + " Pan", "PAN"), (a + " Transpose", "TRANSPOSE"), (a + " Fine", "FINE")])
        pg.column(x + 392, 240, "WAVE " + a, [(a + " Depth+", "DEPTH +"), (a + " Lat+", "LATITUDE +"), (a + " Long+", "LONGITUDE +")], extra=1)
        y = TOP + 3 * PITCH
        art.text(pg.bg, x + 512, y + 14, "VOICE ON", 22)
        pg.key(a + " On", x + 512, y + 78, ICE, 96)
        pg.groups[-1].append(ID[a + " On"])
        voice_middle(pg, x, a, False)
    art.line(pg.bg, [(640, 36), (640, 592)], (120, 120, 116), 2)
    pg.finish(1, sub)

# the twelve two-state switches that do not fit a voice page
pg = Page("LOCK AND VCA")
LK = (69, 379, 689, 999)
for col, (title, suffix, letters, colour) in enumerate((("LOCK A B C", " Lock", "ABC", ICE), ("LOCK D E F", " Lock", "DEF", ICE),
                                                      ("LFO > VCA A B C", " LFO VCA", "ABC", PINK), ("LFO > VCA D E F", " LFO VCA", "DEF", PINK))):
    x = LK[col]
    ids = []
    for r, a in enumerate(letters):
        y = 62 + r * 146
        art.text(pg.bg, x + 115, y + 16, "VOICE " + a, 22)
        pg.key(a + suffix, x + 115, y + 80, colour, 92)
        ids.append(ID[a + suffix])
    pg.groups.append(ids)
    pg.frame(x + 9, 36, 212, 504, title)
art.text(pg.bg, 330, 576, "LOCK: the voice keeps its place and pitch", 22)
art.text(pg.bg, 950, 576, "LFO > VCA: its LFO shapes the loudness", 22)
gc_mark.stamp(pg.bg, 594, 558, 92, WHITE + (255,))
pg.finish(1, 3)

for sub, letters in enumerate(PAIRS):
    pg = Page("MOVE %s %s" % tuple(letters))
    for n, a in enumerate(letters):
        x = n * 640
        pg.column(x + 8, 240, "LFO " + a, [(a + " Ratio", "RATIO"), (a + " Shape", "SHAPE"), (a + " Phase", "PHASE"), (a + " Amount", "AMOUNT")])
        pg.column(x + 392, 240, "PATCH " + a, [(a + " LFO To", "LFO TO"), (a + " Mode", "MODE"), (a + " Type", "TYPE"), (a + " Trim", "RATIO TRIM")])
        voice_middle(pg, x, a, True)
    art.line(pg.bg, [(640, 36), (640, 592)], (120, 120, 116), 2)
    pg.finish(2, sub)

# the settings all six LFOs share, beside a chart of the 25 shapes
pg = Page("MOVE ALL")
pg.column(8, 200, "ALL LFOs", [("Free Rate", "FREE RATE"), ("All Ratio", "ALL RATIO"), ("Shape Shift", "SHAPE SHIFT"), ("Phase Set", "PHASE SET")])
art.text(pg.bg, 318, 60, "FREE CLOCK", 22)
pg.key("LFO Clock", 318, 126, PINK, 92)
pg.groups.append([ID["LFO Clock"]])
art.text(pg.bg, 318, 196, "off: MPC tempo", 20)
pg.frame(228, 36, 180, 180, "CLOCK")
art.text(pg.bg, 318, 278, "SYNC LFOs", 22)
pg.pink("LFO Sync", 318, 342, 92)
jack_on(pg.bg, 318, 438, 50, (214, 214, 208))
art.text(pg.bg, 318, 484, "CLK IN", 20)
gc_mark.stamp(pg.bg, 270, 540, 96, WHITE + (255,))
art.box(pg.bg, 432, 36, 838, 560, 26, None, (206, 206, 200), 2)
tw = art.font(20).getlength("LFO SHAPES") + 22
art.box(pg.bg, 470, 25, tw, 22, 11, WHITE)
art.text(pg.bg, 470 + tw / 2, 36, "LFO SHAPES", 20, INK)
def shape_value(s, p):
    duty = (1.0, 0.75, 0.5, 0.25, 0.12)
    f = lambda v: math.fmod(v, 1.0)
    if s < 5:
        return 1 - p / duty[s] if p < duty[s] else 0
    if s < 10:
        return p / duty[s - 5] if p < duty[s - 5] else 0
    table = {10: lambda: 0.5 - 0.5 * math.cos(2 * math.pi * p), 11: lambda: 2 * p if p < 0.5 else 2 - 2 * p, 12: lambda: 1,
             13: lambda: math.sin(2 * math.pi * p) if p < 0.5 else 0.55 * math.sin(2 * math.pi * (p - 0.5)),
             14: lambda: 1 - 0.25 * int(p * 4), 15: lambda: 0.25 + 0.25 * int(p * 4), 16: lambda: math.exp(-9 * f(p * 2)),
             17: lambda: math.exp(-7 * f(p * 3)), 18: lambda: abs(math.sin(math.pi * p * (1 + int(p * 3)))) * (1 - 0.7 * p),
             19: lambda: math.sin(math.pi * p) * (0.75 + 0.25 * math.sin(14 * math.pi * p)),
             20: lambda: (p / 0.6) ** 2 if p < 0.6 else (0 if p < 0.75 else math.exp(-14 * (p - 0.75))),
             21: lambda: math.exp(-10 * p) if p < 0.25 else (math.exp(-14 * (p - 0.25)) if p < 0.375 else
                         (math.exp(-14 * (p - 0.375)) if p < 0.5 else math.exp(-8 * (p - 0.5)))),
             22: lambda: (1, 0.3, 0.75, 0.1, 0.9, 0.5, 0.2, 0.65)[int(p * 8) & 7], 23: lambda: 1 if p < 0.5 else 0,
             24: lambda: math.sin(math.pi * p / 0.66) if p < 0.66 else math.sin(math.pi * (p - 0.66) / 0.34)}
    return table[s]()


for k, name in enumerate(P[ID["A Shape"]]["choices"]):
    x, y = 446 + (k % 5) * 164, 62 + (k // 5) * 106
    art.line(pg.bg, [(x + 8 + i * 1.3, y + 62 - 46 * shape_value(k, i / 100.001)) for i in range(101)], CYAN, 2.4)
    art.tag(pg.bg, x + 73, y + 84, name, 20, w=132, h=24)
pg.finish(2, 3)

# ---- CHORD -------------------------------------------------------------------------------------------------------------
CHORDS = P[ID["Spread"]]["choices"]
bank = (root / "src/sp_params.h").read_text()
table = bank[bank.index("kChord[26]"):]
table = table[table.index("{") + 1:table.index("};")]
ROWS = [[int(v) for v in m.split(",")] for m in re.findall(r"\{([^{}]*)\}", table)]
assert len(ROWS) == 26


def chord_strip(c):
    """One voice of the chord: its lit cap standing at the semitone, the number under it."""
    w, h = 68, 300
    strip = Image.new("RGBA", (w, h * 26))
    for k, row in enumerate(ROWS):
        im = Image.new("RGBA", (w, h))
        art.over(im, art.cap(34, 44), w / 2 - 17, chord_y(row[c]) - 22)
        art.tag(im, w / 2, 282, "%+d" % row[c] if row[c] else "0", 26, w=62, h=34)
        strip.paste(im, (0, k * h))
    return strip


def chord_y(semi):
    return 228 - (semi + 24) / 60 * 210          # inside the strip; the strip's top is at y = 130


pg = Page("CHORD")
pg.column(8, 196, "CHORD", [("Spread", "CHORD SPREAD"), ("Scale", "SCALE"), ("Octave", "OCTAVE"), ("Transpose", "TRANSPOSE")])
pg.column(212, 196, "PLAY", [("MIDI Mode", "MIDI MODE"), ("Detune", "DETUNE"), ("Glide", "GLIDE"), ("WT Spread", "WT SPREAD")])
pg.column(416, 196, "SHAPE", [("Attack", "ATTACK"), ("Release", "RELEASE"), ("Space", "SPACE"), ("Space Size", "SPACE SIZE")])
art.text(pg.bg, 870, 40, "SEMITONES FOR VOICES A TO F", 22)
art.line(pg.bg, [(644, 130 + chord_y(0)), (1110, 130 + chord_y(0))], OCHRE, 2)
for c, a in enumerate("ABCDEF"):
    x = 670 + c * 80
    art.disc(pg.bg, x, 100, 20, (214, 232, 244))
    art.text(pg.bg, x, 100, a, 22, INK)
    art.slot(pg.bg, x, 132, 244)
    asset("chord_%s.png" % a, lambda c=c: chord_strip(c))
    pg.picture("Spread", "chord_%s.png" % a, 26, x - 34, 130)
gc_mark.stamp(pg.bg, 1152, 70, 100, WHITE + (255,))
for k, (word, what) in enumerate((("DRONE", "holds from your first key; keys move it"),
                                  ("CHORD", "sounds while a key is held"), ("POLY", "each key takes one voice"))):
    y = 482 + 42 * k
    art.tag(pg.bg, 680, y, word, 22, w=100, h=30)
    art.text(pg.bg, 746, y, what, 22, anchor="lm")
pg.finish(3, 0)

# ---- OWN WAVES ---------------------------------------------------------------------------------------------------------
pg = Page("OWN WAVES")
pg.column(8, 196, "CUT", [("Wave File", "FILE"), ("Cut Spread", "SPREAD"), ("Cut Shift", "SHIFT"), ("Cut Stretch", "STRETCH")])
pg.column(212, 196, "GRIT", [("Fold", "FOLD"), ("Bits", "BITS"), ("Metal", "METAL"), ("Harmonics", "HARMONICS")])
pg.column(416, 196, "FINISH", [("Sphere", "SPHERE"), ("Cut Gain", "GAIN"), ("Seam", "SEAM")])
art.box(pg.bg, 630, 36, 640, 560, 26, None, (206, 206, 200), 2)
gc_mark.stamp(pg.bg, 1150, 50, 92, WHITE + (255,))
art.tag(pg.bg, 900, 62, "YOUR WAVE FILE", 22, WHITE)
art.box(pg.bg, 654, 108, 592, 130, 18, (4, 8, 10), OCHRE, 3)
pg.value_text("Wave File", 664, 118, 572, 60, 42)
pg.value_text("Wave Status", 664, 182, 572, 46, 30, CYAN)
jack_on(pg.bg, 700, 300, 64, (214, 214, 208))
art.text(pg.bg, 700, 356, "WAVE IN", 20)
art.line(pg.bg, [(742, 300), (880, 300)])
pg.pink("Rescan", 920, 300, 84)
art.tag(pg.bg, 920, 358, "RESCAN FILES", 20)
for k, line in enumerate(("Turn SPHERE to Own Wave to hear your file.",
                          "Copy WAV files to a folder named Spherez Waves",
                          "at the top of the drive that holds the plugin,",
                          "then press RESCAN FILES.",
                          "The file is cut into 27 waves, one for each place.",
                          "SPREAD: distance between slices. SHIFT: start.",
                          "STRETCH: slice length. GAIN 100: every wave full.")):
    art.text(pg.bg, 950, 402 + 28 * k, line, 21, WHITE if k < 4 else (170, 170, 166))
pg.finish(4, 0)

# ---- checks and files --------------------------------------------------------------------------------------------------
for a in range(len(touch)):
    pa, na, ax, ay, aw, ah = touch[a]
    assert aw >= 48 and ah >= 48, ("small", touch[a])
    for b in range(a + 1, len(touch)):
        pb, nb, bx, by, bw, bh = touch[b]
        if pa == pb and ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah:
            sys.exit("touch areas overlap on %s: %s / %s" % (pa, na, nb))
placed = {n for _, n, *_ in touch} | {"Longitude", "Latitude"}
missing = [p["name"] for p in P[:ID["Wave Status"]] if p["name"] not in placed ]
assert not missing, "not on any page: %s" % missing
for page, mapped in mapped_on.items():
    loose = {n for p, n, *_ in touch if p == page} - mapped - {"Reset Nav", "LFO Sync", "Rescan"}
    assert not loose, "no Q-Link on %s: %s" % (page, loose)
for name, im in assets.items():
    im.save(out / name, optimize=True)
strings = [obj(("key", handle(p["index"])), ("value", p["choices"])) for p in P if p["kind"] == "choice" and p["choices"]]
info = obj(("version", 1), ("type", "CompleteDescription"))
tui = obj(("version", 1), ("componentDefinitions", obj(("version", 2), ("importFiles", []), ("localComponentDefinitions",
          [obj(("key", k), ("value", v)) for k, v in defs.items()]))), ("replacementStrings", strings), ("info", info), ("tabs", tabs))
q = obj(("version", 4), ("info", info), ("Screen Mode Q-Links", obj(("version", 4), ("map", [a for a, _ in links]))),
        ("Program Mode Q-Links", links[0][1]))
for fn, data in (("TUI", obj(("pageData", tui))), ("Q-Links", q)):
    (out / (fn + ".json")).write_text(dump_json(data) + "\n", encoding="utf8")

# the tile's background: the board with the navigator at the right
t = art.board(540, 220, 14)
art.disc(t, 270, 110, 109, OCHRE)
art.disc(t, 270, 110, 94, (9, 9, 11), WHITE, 3)
for ang in [116 + 16 * k for k in range(9)] + [-64 + 16 * k for k in range(9)]:
    a = math.radians(ang)
    art.over(t, art.led(22, LILAC, 0.9), 270 + 76 * math.cos(a) - 11, 110 + 76 * math.sin(a) - 11)
for ang in range(0, 360, 60):
    a = math.radians(ang)
    art.line(t, [(270, 110), (270 + 52 * math.cos(a), 110 + 52 * math.sin(a))], OCHRE, 3)
    art.over(t, art.led(30, ORANGE, 1.0), 270 + 56 * math.cos(a) - 15, 110 + 56 * math.sin(a) - 15)
art.over(t, dark_ball(80), 230, 70)
for x in (46, 108, 432, 494):
    art.line(t, [(x, 62), (x, 172)])
    art.slot(t, x, 96, 76)
    art.over(t, art.cap(), x - 14, 108 + (x % 7) * 5)
    art.over(t, art.lamp_button(46, ICE, True), x - 23, 32)
    art.over(t, art.jack(38), x - 19, 164)
(root / "build").mkdir(exist_ok=True)
t.convert("RGB").save(root / "build/tile_art.png")
print("skin: %d pages, %d images" % (len(tabs), len(assets)))
