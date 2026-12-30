"""Mammothz skin: the live parts on top of the rendered instrument.

    python tools/make_skin.py build/params.json skins --preview docs/skin-preview   (MZ_DRAFT=1: draft plates)

The pages are 3D plates baked with Blender (tools/panel_paint.py, tools/render_plates.py -> tools/chassis/, checked in).
This needs only Pillow + NumPy and writes skins/ (TUI.json, Q-Links.json, PNGs):
  knobs    the plate holds the knob; one film strip holds its pointer line
  values   Labels in display red on the dark windows
  keys     buttons; the picture is only what changes: lettering, the lit lamp above the key, a brighter cap
  waves    three lamps on one film strip (the wave parameter) under three momentary keys
  number   the red two-digit program number, a film strip
  lamps    18 film strips: voice by oscillator
build/show.tsv (tests/probe.cpp "show") gives the previews the values the plugin really shows."""
import argparse, json, math, os, sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter
here = Path(__file__).resolve().parent
sdk = Path(os.getenv("MPC_SDK", here.parents[2]))
sys.path.insert(0, str(sdk / "tools"))
sys.path.insert(0, str(here))
from gen_ui import Obj, obj, entry, component_definition as comp, action, button_data, knob_filmstrip_data, \
    overlay_component, knob_overlay_data, dump_json
import panel_geom as G
from knob_indent_line import indent_line_strip
from panel_paint import font
from panel_paint_names import pname

ap = argparse.ArgumentParser()
ap.add_argument("params", type=Path); ap.add_argument("out", type=Path); ap.add_argument("--preview", type=Path, required=True)
args = ap.parse_args()
for path in (args.out, args.preview):
    path.mkdir(parents=True, exist_ok=True)
P = json.loads(args.params.read_text(encoding="utf8"))["params"]
import re
_src = (here.parent / "src/mz_params.h").read_text(encoding="utf8")
_ids = [a or b for a, b in re.findall(r'\{ "(\w+)",\s*"[^"]*",\s*K::|MZ_(?:LAMP|KEY)\("(\w+)"', _src)]
RANGE = {n: (float(a), float(b)) for n, a, b in re.findall(r'\{ "(\w+)",\s*"[^"]*",\s*K::\w+,\s*(-?[\d.]+),\s*(-?[\d.]+),', _src)}
assert len(_ids) == len(P), "mz_params.h and the build disagree: %d %d" % (len(_ids), len(P))
ID = {n: i for i, n in enumerate(_ids)}
_choices = dict(re.findall(r'\{ "(\w+)",\s*"[^"]*",\s*K::Choice,[^"]*"[^"]*",\s*\d,\s*"([^"]+)"', _src))
for p in P:            # the dump shows "-1|0|+1" as a plain number range; the keys need the list
    if not p["choices"] and _ids[p["index"]] in _choices:
        p["choices"] = _choices[_ids[p["index"]]].split("|")
for p in P:
    lo, hi = RANGE.get(_ids[p["index"]], (0, 7))
    if p["choices"]:
        lo, hi = 0, len(p["choices"]) - 1
    if _ids[p["index"]] in RANGE and not p["choices"]:
        p["min"], p["max"] = lo, hi            # kDefs is the truth (the dump guesses -1..1 from "-1|0|+1")
    p.setdefault("min", lo); p.setdefault("max", hi)
CHASSIS = here / "chassis"
PLATE = "draft" if os.getenv("MZ_DRAFT") else "plate"
PTR = json.loads((CHASSIS / "pointer.json").read_text())
SHOW, TEXT = {}, {}
show = args.params.parent / "show.tsv"
if show.exists():
    for row in show.read_text(encoding="utf8").splitlines():
        i, v, t = (row.split("\t") + [""])[:3]
        SHOW[int(i)], TEXT[int(i)] = float(v), t
VALUE = (255, 92, 66)
LIT = (255, 48, 32)
INK = (34, 34, 36)
FRAMES, SWEEP, KB = 101, 270, G.KNOB_BOX


def handle(i): return "Parameter %d" % i
def rect(*v): return " ".join(str(int(round(x))) for x in v)
def argb(c): return "ff%02x%02x%02x" % tuple(c[:3])
def value(i): return SHOW.get(i, P[i]["default"])
def shown(i): return TEXT.get(i, "")


def norm(i):
    lo, hi = P[i]["min"], P[i]["max"]
    return 0.0 if hi == lo else min(1.0, max(0.0, (value(i) - lo) / float(hi - lo)))


assets = {}
defs = {"knob overlay": overlay_component("KnobOverlay", knob_overlay_data(False), "ff101011"),
        "bipolar overlay": overlay_component("KnobOverlay", knob_overlay_data(True), "ff101011")}
tabs, links, touch = [], [], []
kids, fg = [], None


def acts(over):
    return [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", over),
            action("Enter Pressed", "Show Overlay", "Data", over)]


def asset(name, make):
    if name not in assets:
        assets[name] = make()
    return name


def frame_of(name, frames, v):
    im = assets[name]
    h = im.height // frames
    f = min(frames - 1, max(0, int(round(v * (frames - 1)))))
    return im.crop((0, f * h, im.width, (f + 1) * h))


def value_label(size):
    return obj(("version", 1), ("textStyle", obj(("version", 1), ("font", obj(("version", 1), ("name", "Titillium Web"),
               ("style", "SemiBold"), ("height", float(size)))), ("colour", argb(VALUE)),
               ("justification", "horizontallyCentred verticallyCentred"), ("case", "Original"))), ("type", "Value"), ("handleName", "Data"))


def focus(w, h):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "12ffffff"), ("outlineColour", "ffe8e8e4"),
                 ("backgroundInset", 1.), ("outlineThickness", 2.)), rect(0, 0, w, h), "No", "Show", "WhenFocussed")


def draw_text(x, y, w, h, s, size, col=VALUE):
    ImageDraw.Draw(fg).text((x + w / 2.0, y + h / 2.0), s, font=font(size * .72 / 2, "bold"), fill=col, anchor="mm")


def label(name, i, x, y, w, h, size):
    key = "value %d %d %d" % (w, h, size)
    if key not in defs:
        defs[key] = comp([], [entry("value", "Label", value_label(size), rect(0, 0, w, h), "No", "Show", "Always")],
                         "00000000", ignore_mouse=True)
    kids.append(entry(name, key, obj(("version", 1), ("handleName", "Data")), rect(x, y, w, h), "No", "Show", "Always",
                      remap=[("Data", handle(i))]))
    draw_text(x, y, w, h, shown(i), size)


def picture(name, file, frames, i, x, y):
    im = assets[file]
    w, h = im.width, im.height // frames
    data = Obj([("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", file), ("numFrames", frames), ("handleName", "Data")])
    kids.append(entry(name, "Image", data, rect(x, y, w, h), "No", "Show", "Always", remap=[("Data", handle(i))]))
    fg.alpha_composite(frame_of(file, frames, norm(i)), (int(x), int(y)))


def pointer():
    c = KB / 2.0
    def make():         # a black line across the turned cap, and its white end on the black skirt
        ax, ay, k = PTR["rx"], PTR["ry"], G.KNOB_R / PTR["rx"]
        skirt = indent_line_strip(KB, FRAMES, (c, c + PTR["dy"] * 0.45), (ax, 0), (0, -ay), sweep=SWEEP, rho=(1.10, k * 0.97), width=0.14, depth=0.3, paint=(240, 240, 236))
        cap = indent_line_strip(KB, FRAMES, (c, c + PTR["dy"]), (ax, 0), (0, -ay), sweep=SWEEP, rho=(0.12, 0.90), width=0.17, depth=0.45, paint=(14, 14, 15))
        skirt.alpha_composite(cap)
        return skirt
    return asset("pointer.png", make)


def knob_cell(page, pid, q):
    i = ID[pid]
    x0, y0, x1, y1 = q
    w, h = x1 - x0, y1 - y0
    p = G.parts(q)
    kx, ky = p["knob"]
    wx0, wy0, wx1, wy1 = p["window"]
    size = 30
    over = "bipolar overlay" if P[i]["min"] < 0 else "knob overlay"
    file = pointer()
    key = "cell %d %d %s" % (w, h, over[:2])
    if key not in defs:
        defs[key] = comp(acts(over), [focus(w, h),
                                      entry("knob", "Knob", knob_filmstrip_data(file, FRAMES),
                                            rect(kx - x0 - KB / 2, ky - y0 - KB / 2, KB, KB), "No", "Show", "Always"),
                                      entry("value", "Label", value_label(size), rect(wx0 - x0, wy0 - y0, wx1 - wx0, wy1 - wy0),
                                            "No", "Show", "Always")], "00000000")
    kids.append(entry(P[i]["name"], key, obj(("version", 1), ("handleName", "Data")), rect(x0, y0, w, h), "Yes", "Hide", "Always",
                      remap=[("Data", handle(i))]))
    touch.append((len(tabs), pid, x0, y0, w, h))
    draw_text(wx0, wy0, wx1 - wx0, wy1 - wy0, shown(i), size)
    fg.alpha_composite(frame_of(file, FRAMES, norm(i)), (int(kx - KB / 2), int(ky - KB / 2)))


def glow_led(im, s, x, y, r=6.2):
    """A lit lamp at x, y (cell pixels) on a picture drawn s times larger."""
    glow = Image.new("RGBA", im.size)
    ImageDraw.Draw(glow).ellipse(((x - 11) * s, (y - 11) * s, (x + 11) * s, (y + 11) * s), fill=LIT + (215,))
    im.alpha_composite(glow.filter(ImageFilter.GaussianBlur(4.5 * s)))
    d = ImageDraw.Draw(im)
    d.ellipse(((x - r) * s, (y - r) * s, (x + r) * s, (y + r) * s), fill=(255, 62, 44, 255))
    d.ellipse(((x - 2.6) * s, (y - 3.8) * s, (x + 1.4) * s, (y - 0.4) * s), fill=(255, 218, 204, 255))


def cap_light(im, s, cap):
    """the chosen key's cap is a little brighter"""
    x0, y0, x1, y1 = cap
    ImageDraw.Draw(im).rounded_rectangle(((x0 + 3) * s, (y0 + 3) * s, (x1 - 3) * s, (y1 - 7) * s), 4 * s, fill=(255, 255, 255, 58))


def button(name, i, t, on, off, bid, group, is_on):
    x0, y0, x1, y1 = t
    kids.append(entry(name, "Button", button_data(on, off, bid, group), rect(x0, y0, x1 - x0, y1 - y0), "No", "Show", "Always", remap=[("Data", handle(i))]))
    touch.append((len(tabs), name, x0, y0, x1 - x0, y1 - y0))
    fg.alpha_composite(assets[on if is_on else off], (x0, y0))


def lamp_key(name, i, t, bid, group, toggle):
    """A rendered key with its lamp above. t takes the finger: the key's share of the whole cell."""
    x0, y0, x1, y1 = t
    w, h = x1 - x0, y1 - y0
    cap, (lx, ly) = G.cap_at(t, toggle)
    cap = (cap[0] - x0, cap[1] - y0, cap[2] - x0, cap[3] - y0)

    def lit():
        im = Image.new("RGBA", (w * 3, h * 3))
        cap_light(im, 3, cap)
        glow_led(im, 3, lx - x0, ly - y0)
        return im.resize((w, h), Image.LANCZOS)
    on = asset("on_%d_%d.png" % (w, lx - x0), lit)
    off = asset("clear_%d.png" % w, lambda: Image.new("RGBA", (w, h)))
    button(name, i, t, on, off, bid, group, value(i) >= 0.5 if group == 1 else int(round(value(i) - P[i]["min"])) == bid)


def push_key(name, i, t, cap, word, size=30):
    """A momentary key: its lettering, and a shade over the cap while it is held."""
    x0, y0, x1, y1 = t
    w, h = x1 - x0, y1 - y0
    c = (cap[0] - x0, cap[1] - y0, cap[2] - x0, cap[3] - y0)

    def make(held):
        s = 3
        im = Image.new("RGBA", (w * s, h * s))
        d = ImageDraw.Draw(im)
        if held:
            d.rounded_rectangle(((c[0] + 2) * s, (c[1] + 2) * s, (c[2] - 2) * s, (c[3] - 6) * s), 4 * s, fill=(0, 0, 0, 90))
        cx, cy = (c[0] + c[2]) / 2.0, (c[1] + c[3]) / 2.0 - 2
        if word in ("<", ">"):
            k = -1 if word == "<" else 1
            d.polygon([((cx + 9 * k) * s, cy * s), ((cx - 7 * k) * s, (cy - 10) * s), ((cx - 7 * k) * s, (cy + 10) * s)], fill=INK + (255,))
        elif word:
            d.text((cx * s, cy * s), word, font=font(size * s / 2.0, "bold"), fill=INK + (255,), anchor="mm")
        return im.resize((w, h), Image.LANCZOS)
    tag = "%s_%d_%d" % ({"<": "back", ">": "fwd"}.get(word, word or "plain"), w, c[0])
    button(name, i, t, asset("held_%s.png" % tag, lambda: make(True)), asset("key_%s.png" % tag, lambda: make(False)), 1, 1, False)


def lamp_strip():
    """8 frames: a dark ruby lamp coming up to white hot."""
    n, s = G.LAMP_BOX, 4
    strip = Image.new("RGBA", (n, n * 8))
    for f in range(1, 8):
        t = f / 7.0
        im = Image.new("RGBA", (n * s, n * s))
        c = n * s / 2.0
        glow = Image.new("RGBA", im.size)
        ImageDraw.Draw(glow).ellipse((c - 13 * s, c - 13 * s, c + 13 * s, c + 13 * s), fill=LIT + (int(50 + 175 * t),))
        im.alpha_composite(glow.filter(ImageFilter.GaussianBlur((2 + 2.6 * t) * s)))
        d = ImageDraw.Draw(im)
        r = 8.6 * s
        d.ellipse((c - r, c - r, c + r, c + r), fill=(int(150 + 105 * t), int(16 + 62 * t), int(12 + 42 * t), int(130 + 125 * t)))
        r2 = (2 + 3.5 * t) * s
        hot = Image.new("RGBA", im.size)
        ImageDraw.Draw(hot).ellipse((c - r2, c - r2 - s, c + r2, c + r2 - s), fill=(255, int(120 + 115 * t), int(90 + 125 * t), int(80 + 170 * t)))
        im.alpha_composite(hot.filter(ImageFilter.GaussianBlur(1.6 * s)))
        strip.paste(im.resize((n, n), Image.LANCZOS), (0, f * n))
    return strip


def wave_strip(w, h):
    """8 frames for one oscillator: two turns of the summed wave, as a red trace; a flat line when all are off."""
    s = 3
    strip = Image.new("RGBA", (w, h * 8))
    for m in range(8):
        im = Image.new("RGBA", (w * s, h * s))
        n = (m & 1) + (m >> 1 & 1) + (m >> 2 & 1)
        pts = []
        for i in range(301):
            p = (i / 150.0) % 1.0 if i < 300 else 0.999
            y = 0.0
            if m & 1: y += 1 - 4 * abs(p - 0.5)
            if m & 2: y += 2 * p - 1
            if m & 4: y += 1.0 if p >= 0.5 else -1.0
            pts.append(((12 + (w - 24) * i / 300.0) * s, (h / 2.0 - y / max(1, n) * h * 0.29) * s))
        ImageDraw.Draw(im).line(pts, fill=VALUE + (255,), width=int(2.6 * s), joint="curve")
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, m * h))
    return strip


def number_strip(w, h):
    """100 frames: a red seven-segment number, no leading zero."""
    s, segs = 4, ["abcdef", "bc", "abged", "abgcd", "fgbc", "afgcd", "afgedc", "abc", "abcdefg", "abcdfg"]
    dw, dh, t = 26, 44, 5.5

    def digit(n, col):
        im = Image.new("RGBA", ((dw + 14) * s, h * s))
        d = ImageDraw.Draw(im)
        y0 = (h - dh) / 2.0
        ym, y1, lean = y0 + dh / 2.0, y0 + dh, 0.10
        px = lambda x, y: ((x + 5 + (y1 - y) * lean) * s, y * s)
        ends = dict(a=(0, y0, dw, y0), g=(0, ym, dw, ym), d=(0, y1, dw, y1), f=(0, y0, 0, ym), b=(dw, y0, dw, ym), e=(0, ym, 0, y1), c=(dw, ym, dw, y1))
        for k in segs[n]:
            ax, ay, bx, by = ends[k]
            g, q = 1.4, t / 2.0
            if ay == by:
                pts = [(ax + g, ay), (ax + g + q, ay - q), (bx - g - q, ay - q), (bx - g, ay), (bx - g - q, ay + q), (ax + g + q, ay + q)]
            else:
                pts = [(ax, ay + g), (ax + q, ay + g + q), (ax + q, by - g - q), (ax, by - g), (ax - q, by - g - q), (ax - q, ay + g + q)]
            d.polygon([px(*v) for v in pts], fill=col)
        return im
    strip = Image.new("RGBA", (w, h * 100))
    ghost, on = [digit(8, (150, 20, 12, 46))], [digit(n, (255, 66, 44, 255)) for n in range(10)]
    for n in range(100):
        im = Image.new("RGBA", (w * s, h * s))
        x = [int((w / 2.0 - 41) * s), int((w / 2.0 + 1) * s)]
        for p in x:
            im.alpha_composite(ghost[0], (p, 0))
        ink = Image.new("RGBA", im.size)
        ink.alpha_composite(on[n % 10], (x[1], 0))
        if n > 9:
            ink.alpha_composite(on[n // 10], (x[0], 0))
        im.alpha_composite(ink.filter(ImageFilter.GaussianBlur(3 * s)))
        im.alpha_composite(ink)
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, n * h))
    return strip


def wave_cell(pid, q):
    """Three keys, one per wave. The lamps show the wave parameter (the Q-Link turns it); each key flips one wave."""
    i = ID[pid]
    x0, y0, x1, y1 = q
    w, h = x1 - x0, y1 - y0
    cells = G.key_cells(q, 3)

    def lamps():
        strip = Image.new("RGBA", (w, h * 8))
        for m in range(8):
            im = Image.new("RGBA", (w * 3, h * 3))
            for b, t in enumerate(cells):
                if m >> b & 1:
                    cap, (lx, ly) = G.cap_at(t)
                    cap_light(im, 3, (cap[0] - x0, cap[1] - y0, cap[2] - x0, cap[3] - y0))
                    glow_led(im, 3, lx - x0, ly - y0)
            strip.paste(im.resize((w, h), Image.LANCZOS), (0, m * h))
        return strip
    pic = asset("waves_%d.png" % w, lamps)
    key = "waves %d" % w
    if key not in defs:
        data = Obj([("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", pic), ("numFrames", 8), ("handleName", "Data")])
        defs[key] = comp([], [focus(w, h), entry("lamps", "Image", data, rect(0, 0, w, h), "No", "Show", "Always")], "00000000")
    kids.append(entry(P[i]["name"], key, obj(("version", 1), ("handleName", "Data")), rect(x0, y0, w, h), "Yes", "Hide", "Always", remap=[("Data", handle(i))]))
    fg.alpha_composite(frame_of(pic, 8, norm(i)), (x0, y0))
    for t, k in zip(cells, "tsp"):
        n = ID["w%s%s" % (pid[1], k)]
        push_key(P[n]["name"], n, t, G.cap_at(t)[0], "")


def qmap(groups):
    q = {13 + c - 4 * r: v for c, col in enumerate(groups) for r, v in enumerate(col)}
    return Obj(("Q-Link %d" % n, q.get(n, -1)) for n in range(1, 17))


first = None
for num, (name, fkey, sub, blocks, _) in enumerate(G.PAGES):
    page = G.PAGES[num]
    bg = Image.open(CHASSIS / ("%s_%s.png" % (PLATE, pname(page)))).convert("RGBA")
    assert bg.size == (G.W, G.H)
    fg = Image.new("RGBA", bg.size)
    kids = []
    if name == "MAMMOTHZ":
        x0, y0, x1, y1 = G.LED_WIN
        picture("number", asset("number.png", lambda: number_strip(x1 - x0, y1 - y0)), 100, ID["led"], x0, y0)
        x0, y0, x1, y1 = G.NAME_WIN1
        label("program name", ID["pname"], x0 + 4, y0 + 2, x1 - x0 - 8, y1 - y0 - 4, 32)
        for pid, word, under, t, cap in G.keypad():
            push_key(P[ID[pid]]["name"], ID[pid], t, cap, word, 24 if len(word) > 1 else 30)
        lf = asset("lamps.png", lamp_strip)
        for o in range(3):
            a, b = G.readouts(o)
            label("octave %d" % (o + 1), ID["o%d_oct" % (o + 1)], a[0], a[1], a[2] - a[0], a[3] - a[1], 32)
            picture("wave %d" % (o + 1), asset("trace.png", lambda: wave_strip(b[2] - b[0], b[3] - b[1])), 8, ID["o%d_wave" % (o + 1)], b[0], b[1])
            for v in range(6):
                px, py = G.lamp(v, o)
                picture("lamp %d %d" % (v + 1, o + 1), lf, 8, ID["l%d%d" % (v + 1, o + 1)], px - G.LAMP_BOX // 2, py - G.LAMP_BOX // 2)
    else:
        x0, y0, x1, y1 = G.NAME_WIN
        label("program name", ID["screen"], x0 + 4, y0 + 2, x1 - x0 - 8, y1 - y0 - 4, 32)
        for pid, q, word in (("prev", G.PREV, "<"), ("next", G.NEXT, ">")):
            push_key(P[ID[pid]]["name"], ID[pid], q, (q[0] + 3, q[1] + 1, q[2] - 3, q[3] - 1), word)
    groups, boxes = [], []
    for c, (title, controls) in enumerate(blocks):
        col = []
        for r, ctl in enumerate(controls):
            q = G.cell(name, c, r)
            pid = ctl[0]
            if ctl[1] == "knob":
                knob_cell(name, pid, q)
            elif ctl[1] == "wave":
                wave_cell(pid, q)
            else:
                words = ctl[3] if ctl[1] == "keys" else [""]
                for k, t in enumerate(G.key_cells(q, len(words))):
                    lamp_key(("%s %s" % (P[ID[pid]]["name"], words[k].strip("~"))).strip(), ID[pid], t, 1 if ctl[1] == "toggle" else k,
                             1 if ctl[1] == "toggle" else len(words), ctl[1] == "toggle")
            col.append(ID[pid])
        groups.append(col)
        bx0, _, bx1, _ = G.block(name, c)
        cells = [G.cell(name, c, r) for r in range(len(controls))]
        top = min(q[1] for q in cells)
        bottom = max(q[3] for q in cells)
        boxes.append(rect(bx0 + 2, top - 1, bx1 - bx0 - 4, bottom - top + 2))
    file = "page_%d.png" % num
    assets[file] = bg.convert("RGB")
    tabs.append(obj(("version", 1), ("tabName", name), ("fnKeyIndex", fkey), ("fnKeySubIndex", sub),
                    ("componentDefinition", comp([], kids, "ff101011", bg_image=file)), ("qlinkBoundsData", boxes)))
    links.append(obj(("Tab", fkey + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", qmap(groups))))
    first = first or groups
    im = bg.copy(); im.alpha_composite(fg)
    title = "%02d-%s%s" % (num + 1, name, " LFO" if sub else "")
    im.convert("RGB").save(args.preview / (title + ".png"))
    if num == 0:
        im.convert("RGB").save(args.params.parent / "page1.png")
    d = ImageDraw.Draw(im)
    for b in boxes:
        x, y, w, h = map(int, b.split())
        d.rounded_rectangle((x, y, x + w, y + h), 6, outline=(60, 220, 120), width=2)
    im.convert("RGB").save(args.preview / (title + " (Q-Link frames).png"))

# ---- checks ---------------------------------------------------------------------------------------------------------
for a in range(len(touch)):
    for b in range(a + 1, len(touch)):
        ta, na, ax, ay, aw, ah = touch[a]; tb, nb, bx, by, bw, bh = touch[b]
        if ta == tb and ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah:
            sys.exit("touch areas overlap on page %d: %s / %s" % (ta + 1, na, nb))
placed = {c[0] for p in G.PAGES for _, cs in p[3] for c in cs} | {"prev", "next"}
missing = [n for n in _ids[:ID["screen"]] + ["octave", "tune", "chord"] if n not in placed]
assert not missing, "not on any page: %s" % missing

total = 0
for name, im in assets.items():
    im.save(args.out / name, optimize=True)
    if not name.startswith("page_"):
        total += im.width * im.height * 4
print("skin: %d images, film strips and pictures unpack to %.1f MB (pages %.1f MB)" %
      (len(assets), total / 1e6, len(tabs) * 1280 * 628 * 4 / 1e6))
strings = [obj(("key", handle(p["index"])), ("value", p["choices"])) for p in P if p["choices"]]
info = obj(("version", 1), ("type", "CompleteDescription"))
tui = obj(("version", 1), ("componentDefinitions", obj(("version", 2), ("importFiles", []), ("localComponentDefinitions",
          [obj(("key", k), ("value", v)) for k, v in defs.items()]))), ("replacementStrings", strings), ("info", info), ("tabs", tabs))
q = obj(("version", 4), ("info", info), ("Screen Mode Q-Links", obj(("version", 4), ("map", links))),
        ("Program Mode Q-Links", qmap(first)))
for fn, data in (("TUI", obj(("pageData", tui))), ("Q-Links", q)):
    (args.out / (fn + ".json")).write_text(dump_json(data) + "\n", encoding="utf8")

# the Sounds tile's background: aluminium, a black plate with lamps and three turned knobs, the wood rail below
s4 = 2
metal = Image.open(CHASSIS / "metal.png").convert("RGBA").crop((0, 0, 1080, 440))
art = metal.resize((540 * s4, 220 * s4))
rail = Image.open(CHASSIS / "rail.png").convert("RGBA").crop((600, 20, 1680, 100))
art.paste(rail, (0, 184 * s4))
d = ImageDraw.Draw(art)
d.rectangle((12 * s4, 10 * s4, 528 * s4, 176 * s4), fill=(14, 14, 15, 255))
d.rounded_rectangle((17 * s4, 15 * s4, 523 * s4, 171 * s4), 8 * s4, outline=(232, 232, 228, 255), width=2 * s4)
for v in range(6):
    cx, cy, on = (70 + 80 * v) * s4, 32 * s4, v in (0, 1, 3, 4)
    if on:
        glow = Image.new("RGBA", art.size)
        ImageDraw.Draw(glow).ellipse((cx - 15 * s4, cy - 15 * s4, cx + 15 * s4, cy + 15 * s4), fill=LIT + (210,))
        art.alpha_composite(glow.filter(ImageFilter.GaussianBlur(6 * s4)))
    ImageDraw.Draw(art).ellipse((cx - 8 * s4, cy - 8 * s4, cx + 8 * s4, cy + 8 * s4), fill=(255, 72, 50, 255) if on else (84, 14, 12, 255))
plate = Image.open(CHASSIS / ("%s_mammothz.png" % PLATE)).convert("RGBA")
kx, ky = G.parts(G.cell("MAMMOTHZ", 0, 0))["knob"]
for k in range(3):
    im = plate.crop((kx - 42, ky - 42, kx + 42, ky + 42))
    im.alpha_composite(frame_of("pointer.png", FRAMES, (0.25, 0.5, 0.75)[k]))
    m = Image.new("L", (84 * 4, 84 * 4))
    ImageDraw.Draw(m).ellipse((8 * 4, 5 * 4, 76 * 4, 76 * 4), fill=255)
    m = m.resize((84, 84), Image.LANCZOS)
    n = 116 * s4
    art.paste(im.resize((n, n), Image.LANCZOS), ((130 + 140 * k) * s4 - n // 2, 112 * s4 - n // 2), m.resize((n, n), Image.LANCZOS))
art.resize((540, 220), Image.LANCZOS).save(args.params.parent / "tile_art.png")
