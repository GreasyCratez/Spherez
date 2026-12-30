"""The parts of the Spherez faceplate, drawn in code with Pillow and NumPy: matte black circuit board, silver rails,
nickel jacks, black rubber encoders, lit buttons, LEDs, slim sliders, ochre tags and white wiring. Our own drawing."""
import math
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

here = Path(__file__).resolve().parent
S = 4                                                # supersampling
BLACK = (15, 15, 17)
WHITE = (238, 238, 234)
OCHRE = (196, 155, 84)
LILAC = (188, 160, 255)
ORANGE = (255, 98, 62)
PINK = (255, 138, 190)
CYAN = (96, 232, 240)
ICE = (205, 236, 250)
INK = (14, 13, 12)


@lru_cache(maxsize=None)
def font(size):
    return ImageFont.truetype(str(here / "fonts" / "BarlowSemiCondensed-SemiBold.ttf"), int(size))


def text(img, x, y, s, size, col=WHITE, anchor="mm", bold=0.35, track=0.0):
    """Print with a little extra weight, like screen-printed panel lettering. x, y in pixels of img."""
    big = Image.new("RGBA", img.size) if False else None
    f = font(size * 3)
    w = int(f.getlength(s) + track * 3 * max(0, len(s) - 1) + size * 2)
    h = int(size * 3 * 1.6)
    lay = Image.new("L", (w, h))
    d = ImageDraw.Draw(lay)
    px = size
    for ch in (s if track else [s]):
        d.text((px, h / 2), ch, font=f, fill=255, anchor="lm", stroke_width=int(round(bold * 3)), stroke_fill=255)
        px += f.getlength(ch) + track * 3
    lay = lay.resize((int(round(w / 3)), int(round(h / 3))), Image.LANCZOS)
    tw = (f.getlength(s) + track * 3 * max(0, len(s) - 1)) / 3
    left = x - (tw / 2 if anchor[0] == "m" else (tw if anchor[0] == "r" else 0))
    ink = Image.new("RGBA", lay.size, tuple(col[:3]) + (255,))
    ink.putalpha(lay)
    img.alpha_composite(ink, (int(round(left - size / 3)), int(round(y - lay.height / 2))))


def aa(w, h, draw):
    """Draw at S times the size and scale down."""
    im = Image.new("RGBA", (w * S, h * S))
    draw(ImageDraw.Draw(im), S)
    return im.resize((w, h), Image.LANCZOS)


def over(dst, src, x, y):
    dst.alpha_composite(src, (int(round(x)), int(round(y))))


# ---- lit solids ----------------------------------------------------------------------------------------------------------
def grid(size):
    n = size * S
    y, x = np.mgrid[0:n, 0:n].astype(float)
    c = (n - 1) / 2
    return (x - c) / (n / 2), (y - c) / (n / 2)


def shade(nx, ny, nz, base, spec=0.5, sharp=30, amb=0.55, diff=0.55):
    """Light from the upper left. base: (r,g,b) or an array h x w x 3, all 0..255."""
    L = np.array((-0.45, -0.65, 0.61))
    L = L / np.linalg.norm(L)
    nd = nx * L[0] + ny * L[1] + nz * L[2]
    H = L + (0, 0, 1)
    H = H / np.linalg.norm(H)
    nh = np.clip(nx * H[0] + ny * H[1] + nz * H[2], 0, 1)
    col = np.asarray(base, float) * (amb + diff * np.clip(nd, 0, 1))[..., None]
    return np.clip(col + 255 * spec * (nh ** sharp)[..., None], 0, 255)


def paint(dst_rgb, dst_a, col, mask):
    """Lay col (h x w x 3) over the buffers where mask (0..1)."""
    k = mask[..., None]
    dst_rgb[...] = dst_rgb * (1 - k) + col * k
    dst_a[...] = dst_a + mask * (1 - dst_a)


def cover(d, edge):
    return np.clip((edge - d) * d.shape[0] / 2 + 0.5, 0, 1)


def dome_normals(u, v, radius, flat=0.0):
    """Normals of a cap of `radius`: flat in the middle up to `flat`, rounded off to the rim."""
    r = np.sqrt(u * u + v * v) / radius
    t = np.clip((r - flat) / (1 - flat), 0, 0.985)
    nz = np.sqrt(1 - t * t)
    k = t / np.maximum(r * radius, 1e-6)
    return u * k, v * k, nz


def finish(rgb, a, size, shadow=0.0, dy=3):
    im = Image.fromarray(np.dstack((np.clip(rgb, 0, 255), a * 255)).astype(np.uint8), "RGBA").resize((size, size), Image.LANCZOS)
    if shadow:
        sh = Image.new("RGBA", (size, size))
        m = im.getchannel("A").point(lambda p: int(p * shadow))
        sh.paste((0, 0, 0, 255), (dy - 1, dy), m)
        sh = sh.filter(ImageFilter.GaussianBlur(2.2))
        sh.alpha_composite(im)
        return sh
    return im


@lru_cache(maxsize=None)
def encoder_body(size):
    """A black rubber encoder on a thin nickel washer, seen from above and a touch below."""
    u, v = grid(size)
    n = size * S
    rgb, a = np.zeros((n, n, 3)), np.zeros((n, n))
    r = np.sqrt(u * u + v * v)
    ang = np.arctan2(v, u)
    # washer
    nx, ny, nz = dome_normals(u, v, 0.93, 0.86)
    paint(rgb, a, shade(nx, ny, nz, (122, 118, 110), 0.55, 16, 0.5, 0.7), cover(r, 0.93))
    paint(rgb, a, np.full((n, n, 3), 6.0), cover(r, 0.80))
    # skirt with fine grip ribs
    nx, ny, nz = dome_normals(u, v, 0.76, 0.55)
    ribs = 0.82 + 0.3 * (np.cos(ang * 30) > 0)
    side = shade(nx, ny, nz, (38, 38, 42), 0.22, 10, 0.55, 0.9) * np.where(r > 0.56, ribs, 1.0)[..., None]
    paint(rgb, a, side, cover(r, 0.76))
    # cap
    nx, ny, nz = dome_normals(u, v, 0.58, 0.62)
    paint(rgb, a, shade(nx, ny, nz, (30, 30, 34), 0.42, 22, 0.75, 0.7), cover(r, 0.58))
    # soft gloss
    g = np.exp(-(((u + 0.2) / 0.22) ** 2 + ((v + 0.3) / 0.14) ** 2))
    rgb += 46 * g[..., None] * cover(r, 0.56)[..., None]
    return finish(rgb, a, size, 0.75, 3)


def encoder(size, deg):
    im = encoder_body(size).copy()
    a = math.radians(deg)

    def mark(d, s):
        c = size * s / 2
        p = lambda rr: (c + math.sin(a) * rr * size * s / 2, c - math.cos(a) * rr * size * s / 2)
        d.line((p(0.24), p(0.72)), fill=(0, 0, 0, 200), width=int(8.5 * s * size / 72))
        d.line((p(0.26), p(0.70)), fill=(250, 250, 245, 255), width=int(5.2 * s * size / 72))
        for q in (0.26, 0.70):
            x, y = p(q)
            rr = 2.6 * s * size / 72
            d.ellipse((x - rr, y - rr, x + rr, y + rr), fill=(250, 250, 245, 255))

    im.alpha_composite(aa(size, size, mark))
    return im


def encoder_strip(size, frames=101, sweep=290):
    strip = Image.new("RGBA", (size, size * frames))
    for f in range(frames):
        strip.paste(encoder(size, -sweep / 2 + sweep * f / (frames - 1)), (0, f * size))
    return strip


@lru_cache(maxsize=None)
def jack(size):
    """A nickel jack: hex nut, round collar, dark hole."""
    u, v = grid(size)
    n = size * S
    rgb, a = np.zeros((n, n, 3)), np.zeros((n, n))
    r = np.sqrt(u * u + v * v)
    ang = np.arctan2(v, u) + 0.2
    hexr = r * np.cos((ang % (math.pi / 3)) - math.pi / 6)
    face = np.floor(ang / (math.pi / 3))
    tone = 188 + 34 * np.sin(face * 1.9 + 0.7) - 26 * (u + v)
    nut = np.dstack((tone, tone * 0.985, tone * 0.955))
    paint(rgb, a, nut, cover(hexr, 0.83))
    paint(rgb, a, nut * 0.55, cover(hexr, 0.83) - cover(hexr, 0.78))
    nx, ny, nz = dome_normals(u, v, 0.66, 0.6)
    paint(rgb, a, shade(nx, ny, nz, (196, 196, 192), 0.8, 14, 0.5, 0.6), cover(r, 0.66))
    paint(rgb, a, shade(-nx, -ny, nz, (90, 90, 88), 0.2, 14, 0.6, 0.6), cover(r, 0.46))
    hole = np.full((n, n, 3), 8.0) + 40 * np.exp(-((r - 0.32) / 0.04) ** 2 * 1.0)[..., None] * np.clip(v * 3, 0, 1)[..., None]
    paint(rgb, a, hole, cover(r, 0.38))
    return finish(rgb, a, size, 0.7, 3)


@lru_cache(maxsize=None)
def lamp_button(size, col, lit=True):
    """A round push button lit from inside: nickel ring, milky dome."""
    u, v = grid(size)
    n = size * S
    rgb, a = np.zeros((n, n, 3)), np.zeros((n, n))
    r = np.sqrt(u * u + v * v)
    nx, ny, nz = dome_normals(u, v, 0.80, 0.78)
    paint(rgb, a, shade(nx, ny, nz, (170, 166, 156), 0.7, 14, 0.45, 0.6), cover(r, 0.80))
    paint(rgb, a, np.full((n, n, 3), 12.0), cover(r, 0.68))
    c = np.array(col, float)
    if lit:
        core = np.exp(-(r / 0.42) ** 2)[..., None]
        body = c * (0.86 + 0.14 * (1 - core)) * (1 - 0.55 * core) + 255 * 0.55 * core
        body = body * (1 - 0.22 * np.clip((r - 0.42) / 0.24, 0, 1))[..., None]
    else:
        nx, ny, nz = dome_normals(u, v, 0.66, 0.5)
        body = shade(nx, ny, nz, c * 0.28, 0.25, 18)
    paint(rgb, a, body, cover(r, 0.64))
    g = np.exp(-(((u + 0.2) / 0.16) ** 2 + ((v + 0.26) / 0.10) ** 2))
    rgb += (150 if lit else 70) * g[..., None] * cover(r, 0.62)[..., None]
    im = finish(rgb, a, size, 0.6, 3)
    if lit:
        halo = Image.new("RGBA", (size, size))
        ImageDraw.Draw(halo).ellipse((size * 0.12, size * 0.12, size * 0.88, size * 0.88), fill=tuple(col) + (120,))
        halo = halo.filter(ImageFilter.GaussianBlur(size * 0.07))
        halo.alpha_composite(im)
        return halo
    return im


@lru_cache(maxsize=None)
def led(size, col, bright=1.0, white=False):
    """A round LED in its dot of light; size includes the glow."""
    c = size / 2
    out = Image.new("RGBA", (size, size))
    if bright > 0.4:
        g = Image.new("RGBA", (size, size))
        ImageDraw.Draw(g).ellipse((c - size * 0.36, c - size * 0.36, c + size * 0.36, c + size * 0.36), fill=tuple(col) + (int(150 * bright),))
        out.alpha_composite(g.filter(ImageFilter.GaussianBlur(size * 0.09)))

    def dot(d, s):
        rr = size * 0.27 * s
        base = tuple(int(v * (0.3 + 0.7 * bright)) for v in col)
        d.ellipse((c * s - rr - 2 * s, c * s - rr - 2 * s, c * s + rr + 2 * s, c * s + rr + 2 * s), fill=(6, 6, 8, 255))
        d.ellipse((c * s - rr, c * s - rr, c * s + rr, c * s + rr), fill=base + (255,))
        if bright > 0.4:
            k = rr * (0.7 if white else 0.5)
            hot = (255, 255, 255, 255) if white else tuple(int(v + (255 - v) * 0.45) for v in col) + (255,)
            d.ellipse((c * s - k, c * s - k, c * s + k, c * s + k), fill=hot)

    out.alpha_composite(aa(size, size, dot))
    return out


def slot(img, x, y, h, w=12):
    """The slot a slim slider runs in."""
    def draw(d, s):
        d.rounded_rectangle((3 * s, 3 * s, (w + 3) * s, (h + 3) * s), w / 2 * s, fill=(0, 0, 0, 255), outline=(92, 90, 86, 255), width=int(1.6 * s))
        d.line(((w / 2 + 3) * s, 10 * s, (w / 2 + 3) * s, (h - 4) * s), fill=(58, 46, 28, 255), width=3 * s)

    over(img, aa(w + 6, h + 6, draw), x - w / 2 - 3, y - 3)


@lru_cache(maxsize=None)
def cap(w=28, h=40):
    """The clear slider cap with a white LED in it."""
    out = Image.new("RGBA", (w, h))
    g = Image.new("RGBA", (w, h))
    ImageDraw.Draw(g).ellipse((w / 2 - 11, h / 2 - 11, w / 2 + 11, h / 2 + 11), fill=(190, 222, 255, 200))
    out.alpha_composite(g.filter(ImageFilter.GaussianBlur(4)))

    def draw(d, s):
        d.rounded_rectangle((5 * s, 5 * s, (w - 5) * s, (h - 5) * s), 4 * s, fill=(70, 86, 108, 225), outline=(190, 215, 240, 255), width=int(1.5 * s))
        d.rectangle((7 * s, 7 * s, (w - 7) * s, 12 * s), fill=(150, 180, 214, 190))
        d.rectangle((7 * s, (h - 11) * s, (w - 7) * s, (h - 7) * s), fill=(30, 40, 56, 220))
        d.ellipse(((w / 2 - 5) * s, (h / 2 - 5) * s, (w / 2 + 5) * s, (h / 2 + 5) * s), fill=(255, 255, 255, 255))

    out.alpha_composite(aa(w, h, draw))
    return out


def fader_strip(h, frames=41):
    """Cap positions for a level slider: a strip 28 wide, h high; frame 0 = bottom."""
    c = cap()
    strip = Image.new("RGBA", (28, h * frames))
    for f in range(frames):
        strip.paste(c, (0, f * h + int(round((h - c.height) * (1 - f / (frames - 1))))))
    return strip


# ---- print ----------------------------------------------------------------------------------------------------------------
def line(img, pts, col=WHITE, w=2.2):
    xs, ys = [p[0] for p in pts], [p[1] for p in pts]
    x0, y0 = int(min(xs)) - 6, int(min(ys)) - 6
    W, H = int(max(xs)) - x0 + 8, int(max(ys)) - y0 + 8
    over(img, aa(W, H, lambda d, s: d.line([((x - x0) * s, (y - y0) * s) for x, y in pts], fill=tuple(col) + (255,),
                                            width=int(w * s), joint="curve")), x0, y0)


def curve(p0, p1, p2, p3, n=40):
    out = []
    for i in range(n + 1):
        t = i / n
        k = ((1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3)
        out.append(tuple(sum(k[j] * p[a] for j, p in enumerate((p0, p1, p2, p3))) for a in (0, 1)))
    return out


def box(img, x, y, w, h, r, fill=None, outline=None, width=2.0):
    W, H = int(w) + 4, int(h) + 4
    over(img, aa(W, H, lambda d, s: d.rounded_rectangle((2 * s, 2 * s, (w + 2) * s, (h + 2) * s), r * s,
                 fill=tuple(fill) + (255,) if fill else None, outline=tuple(outline) + (255,) if outline else None,
                 width=int(width * s))), x - 2, y - 2)


def disc(img, x, y, r, fill=None, outline=None, width=2.0):
    box(img, x - r, y - r, 2 * r, 2 * r, r, fill, outline, width)


def tag(img, x, y, s, size=20, fill=OCHRE, col=INK, w=None, h=None):
    """A small rounded label."""
    w = w or int(font(size).getlength(s) + size * 0.9)
    h = h or size + 5
    box(img, x - w / 2, y - h / 2, w, h, h / 2.6, fill)
    text(img, x, y, s, size, col)


def globe(img, x, y, r, kind):
    """The little wire ball drawings beside the navigation jacks."""
    n = int(2 * r + 8)

    def draw(d, s):
        c = n * s / 2
        R = r * s
        wc = WHITE + (255,)
        w = int(2 * s)
        d.ellipse((c - R, c - R, c + R, c + R), outline=wc, width=w)
        if kind == "lat":
            d.arc((c - R, c - R * 0.4, c + R, c + R * 0.4), 0, 180, fill=wc, width=w)
            for a in range(195, 345, 30):
                d.arc((c - R, c - R * 0.4, c + R, c + R * 0.4), a, a + 16, fill=wc, width=w)
        elif kind == "long":
            d.arc((c - R * 0.42, c - R, c + R * 0.42, c + R), 90, 270, fill=wc, width=w)
            for a in range(285, 435, 30):
                d.arc((c - R * 0.42, c - R, c + R * 0.42, c + R), a, a + 16, fill=wc, width=w)
        else:
            d.line((c, c, c + R * 0.62, c - R * 0.55), fill=wc, width=w)
            d.arc((c - R, c - R * 0.35, c + R, c + R * 0.35), 0, 180, fill=wc, width=w)

    over(img, aa(n, n, draw), x - n / 2, y - n / 2)


def board(W=1280, H=628, rail=22):
    """Matte black faceplate between two brushed silver rails with slotted screw holes."""
    rng = np.random.default_rng(7)
    y, x = np.mgrid[0:H, 0:W].astype(float)
    g = rng.normal(0, 1.1, (H, W))
    sheen = 5 * np.exp(-((x - W * 0.3 - y * 0.6) / 260) ** 2)
    rgb = np.dstack([BLACK[i] + g + sheen for i in range(3)])
    brush = np.repeat(rng.normal(0, 1, (H, W // 16 + 1)), 16, 1)[:, :W] * 7
    for top in (0, H - rail):
        t = (y[top:top + rail] - top) / (rail - 1)
        tone = np.interp(t, [0, 0.12, 0.5, 0.88, 1], [120, 228, 190, 168, 80]) + brush[top:top + rail]
        rgb[top:top + rail] = np.dstack((tone, tone, tone * 1.02))
    im = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).convert("RGBA")
    for sx in (44, W - 100):
        for top in (0, H - rail):
            box(im, sx, top + 4, 56, rail - 8, (rail - 8) / 2, (246, 246, 242), (70, 70, 72), 2)
    return im
