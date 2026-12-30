"""The print on Mammothz's panel, one picture per page (2x screen pixels), all drawn here; our own mark only.
    python tools/panel_paint.py       writes tools/chassis/print_<page>.png and wood.png"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gc_mark  # noqa: E402
import panel_geom as G  # noqa: E402
from panel_paint_names import pname  # noqa: E402

S = 2
FIELD = (11, 11, 12)
WHITE = (236, 236, 232)
BONE = WHITE
SOFT = (176, 176, 172)
RULE = (120, 120, 118)
OUT = os.path.join(HERE, "chassis")


def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf", "wide": "ArchivoBlack-Regular.ttf"}[kind]
    return ImageFont.truetype(os.path.join(HERE, "fonts", name), int(round(size * S)))


def text(d, x, y, s, size, fill=BONE, anchor="mm", kind="semi", track=0.0):
    f = font(size, kind)
    if not track:
        d.text((x * S, y * S), s, font=f, fill=fill, anchor=anchor)
        return f.getlength(s) / S
    total = sum(f.getlength(c) for c in s) + track * S * (len(s) - 1)
    cx = x * S - (total / 2 if anchor[0] == "m" else 0)
    for c in s:
        d.text((cx, y * S), c, font=f, fill=fill, anchor="l" + anchor[1])
        cx += f.getlength(c) + track * S
    return total / S


def box(d, q, r, fill=None, outline=None, width=1):
    d.rounded_rectangle([v * S for v in q], radius=r * S, fill=fill, outline=outline, width=int(width * S))


def line(d, p, fill, w=1.0):
    d.line([(a * S, b * S) for a, b in p], fill=fill, width=max(1, int(w * S)))


def wide(im, cx, cy, s, size, stretch=1.35, fill=WHITE, kind="bold", track=0.6):
    """Broad capitals: the letters are drawn, then stretched sideways."""
    k = 3
    f = ImageFont.truetype(font(size, kind).path, int(size * S * k))
    w = sum(f.getlength(ch) for ch in s) + track * S * k * (len(s) - 1)
    m = Image.new("L", (int(w) + 40, int(size * S * k * 1.8)))
    d, x = ImageDraw.Draw(m), 20
    for ch in s:
        d.text((x, m.height // 2), ch, font=f, fill=255, anchor="lm")
        x += f.getlength(ch) + track * S * k
    m = m.resize((int(m.width * stretch / k), m.height // k), Image.LANCZOS)
    im.paste(Image.new("RGB", m.size, fill), (int(cx * S - m.width / 2), int(cy * S - m.height / 2)), m)
    return m.width / S


def ticks(d, cx, cy, r):
    for k in range(11):
        a = math.radians(-135 + 27 * k)
        s, c = math.sin(a), -math.cos(a)
        big = k in (0, 5, 10)
        line(d, [(cx + s * (r + 4), cy + c * (r + 4)), (cx + s * (r + (12 if big else 10)), cy + c * (r + (12 if big else 10)))], WHITE, 2.0 if big else 1.3)


def wave_icon(d, cx, cy, kind, w=26, h=14, col=WHITE):
    x0, x1, t, b = cx - w / 2, cx + w / 2, cy - h / 2, cy + h / 2
    pts = {"tri": [(x0, b), (cx, t), (x1, b)], "saw": [(x0, b), (x1 - 5, t), (x1 - 5, b)], "down": [(x0 + 5, b), (x0 + 5, t), (x1, b)],
           "pulse": [(x0, b), (x0 + 4, b), (x0 + 4, t), (x1 - 8, t), (x1 - 8, b), (x1, b)]}[kind]
    line(d, pts, col, 2.2)


def caption(d, cx, y, s):
    if s.startswith("~"):
        wave_icon(d, cx, y, s[1:])
    else:
        text(d, cx, y, s, 21, WHITE)


def heading(im, d, cx, y, s, x0, x1):
    """a control's name with a thin rule at both sides"""
    w = text(d, cx, y, s, 22, WHITE)
    for a, b in ((x0 + 10, cx - w / 2 - 8), (cx + w / 2 + 8, x1 - 10)):
        if b - a > 8:
            line(d, [(a, y), (b, y)], RULE, 1.4)


def two_lines(s, limit):
    f = font(22)
    if f.getlength(s) / S <= limit:
        return [s]
    words = s.split(" ")
    best = min(range(1, len(words)), key=lambda i: max(f.getlength(" ".join(words[:i])), f.getlength(" ".join(words[i:]))))
    return [" ".join(words[:best]), " ".join(words[best:])]


def brushed(seed=5):
    """Aluminium with a fine sideways grain, for the whole front."""
    rng = np.random.default_rng(seed)
    h, w = G.H * S, G.W * S
    fine = rng.normal(0, 1, (h, w // 40 + 2))
    fine = np.asarray(Image.fromarray(fine.astype(np.float32)).resize((w, h), Image.BICUBIC))
    broad = np.asarray(Image.fromarray(rng.normal(0, 1, (h, w // 300 + 2)).astype(np.float32)).resize((w, h), Image.BICUBIC))
    v = 196 + 7 * fine + 5 * broad
    return Image.fromarray(np.clip(np.stack([v, v + 1, v + 2], -1), 0, 255).astype(np.uint8))


def paint(page):
    name, fkey, sub, blocks, helps = page
    im = brushed(9)
    d = ImageDraw.Draw(im)
    for q in G.plates(name):
        d.rectangle([v * S for v in q], fill=FIELD)
        box(d, (q[0] + 5, q[1] + 5, q[2] - 5, q[3] - 5), 9, None, WHITE, 1.8)
    for p in G.PLATES[name]:
        for c in p[1:]:
            x = G.spans(name)[c][0]
            line(d, [(x, G.TOP + 5), (x, G.BOT - 5)], WHITE, 1.4)
    for c, (title, controls) in enumerate(blocks):
        x0, y0, x1, y1 = G.block(name, c)
        wide(im, (x0 + x1) / 2, y0 + 20, title, 19)
        for r, ctl in enumerate(controls):
            q = G.cell(name, c, r)
            if r:
                line(d, [(x0 + 12, q[1] - 1), (x1 - 12, q[1] - 1)], RULE, 1.1)
            if ctl[1] == "knob":
                p = G.parts(q)
                ticks(d, p["knob"][0], p["knob"][1], G.KNOB_R)
                text(d, p["name"][0], p["name"][1], ctl[2], 22, WHITE)
            elif ctl[1] == "toggle":
                lines = two_lines(ctl[2], q[2] - q[0] - 108)
                for i, s in enumerate(lines):
                    text(d, q[0] + 100, q[1] + 68 + (i - (len(lines) - 1) / 2) * 25, s, 22, WHITE, "lm")
            else:
                heading(im, d, (q[0] + q[2]) / 2, q[1] + 12, ctl[2], q[0], q[2])
                words = ctl[3] if ctl[1] == "keys" else ["~tri", "~saw", "~pulse"]
                for t, s in zip(G.key_cells(q, len(words)), words):
                    caption(d, (t[0] + t[2]) / 2, q[1] + 110, s)
    if name == "MAMMOTHZ":
        x0, x1 = G.SYSTEM
        wide(im, (x0 + x1) / 2, G.TOP + 20, "PROGRAMS", 19)
        text(d, (x0 + x1) / 2, 123, "PROGRAM", 21, WHITE)
        for pid, word, under, t, cap in G.keypad():
            if under:
                text(d, (t[0] + t[2]) / 2, cap[3] + 13, under, 18, WHITE)
        x0, x1 = G.VOICES
        wide(im, (x0 + x1) / 2, G.TOP + 20, "OSCILLATORS", 19)
        for o in range(3):
            y = G.VROW + o * G.VPITCH
            if o:
                line(d, [(x0 + 6, y - 2), (x1 - 0, y - 2)], WHITE, 1.4)
            wide(im, x0 + 29, y + 51, "%d" % (o + 1), 38, 1.25, kind="wide")
            a, b = G.readouts(o)
            text(d, (a[0] + a[2]) / 2, y + 14, "OCTAVE", 18, WHITE)
            text(d, (b[0] + b[2]) / 2, y + 14, "WAVEFORM", 18, WHITE)
            text(d, x0 + 34, y + 132, "VOICE", 18, WHITE)
            for v in range(6):
                text(d, G.lamp(v, o)[0], y + 132, "%d" % (v + 1), 20, WHITE)
    for c, title, lines in helps:
        x0, y0, x1, y1 = G.block(name, c)
        wide(im, (x0 + x1) / 2, y0 + 20, title, 19)
        for i, s in enumerate(lines):
            w = text(d, x0 + 20, y0 + 84 + i * 34, s, 22, WHITE, "lm", "medium")
            assert x0 + 20 + w <= x1 - 12, "help line too wide: " + s
    # the name plate on the wood
    x0, y0, x1, y1 = G.PLATE
    box(d, (x0 + 4, y0 + 4, x1 - 4, y1 - 4), 3, None, (90, 90, 92), 1.0)
    wide(im, (x0 + x1) / 2, y0 + 18, "mammothz", 34, 1.42, (16, 16, 17), "wide", -0.6)
    wide(im, (x0 + x1) / 2, y0 + 40, "Synthesizer", 13, 1.5, (16, 16, 17), "wide", 0.2)
    if name != "MAMMOTHZ":
        d.rectangle([v * S for v in G.INSET], fill=FIELD)
    return im


def grain(w, h, seed, along_x):
    """Oiled brown wood, 2x: long wavy fibres along one side."""
    rng = np.random.default_rng(seed)
    L, T = (w, h) if along_x else (h, w)
    L, T = L * S, T * S
    x = np.arange(L)[None, :]
    y = np.arange(T)[:, None] + 7 * np.sin(x / 410.0 + seed) + 3 * np.sin(x / 133.0)
    def bands(period, s):
        n = int(T / period) + 14
        v = np.random.default_rng(s).normal(0, 1, n)
        return np.interp((y / period + 4).ravel(), np.arange(n), v).reshape(y.shape)
    fine = np.asarray(Image.fromarray(rng.normal(0, 1, (T, L // 26 + 2)).astype(np.float32)).resize((L, T), Image.BICUBIC))
    v = 0.55 * bands(17.0, seed + 1) + 0.35 * bands(6.0, seed + 2) + 0.30 * fine
    a = np.stack([158 + 17 * v, 84 + 13 * v, 38 + 8 * v], -1)
    if not along_x:
        a = a.transpose(1, 0, 2)
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for page in G.PAGES:
        paint(page).save(os.path.join(OUT, "print_%s.png" % pname(page)))
    grain(G.EDGE, G.H, 11, False).save(os.path.join(OUT, "wood.png"))
    rail = grain(G.W, G.H - G.RAIL + 8, 23, True)
    gc_mark.stamp(rail, 34 * S, 12 * S, 104 * S, (246, 236, 214, 255))
    rail.save(os.path.join(OUT, "rail.png"))
    brushed().save(os.path.join(OUT, "metal.png"))
    print("print: %d pages" % len(G.PAGES))
