"""Where everything sits on Mammothz's pages (screen pixels, 1280 x 628). panel_paint.py, render_plates.py and
make_skin.py all read this file, so the print, the hardware and the touch areas cannot drift apart.

The instrument: a brushed aluminium front with black plates let into it, white print, black fluted knobs with bright
turned caps, square keys with a red lamp above each, red displays, and an oiled wood rail with the name plate below.
Every column of controls is one Q-Link column, top to bottom."""
W, H = 1280, 628
PPU = 100.0
TILT = 15.0
EDGE = 14                     # wood cheeks
KNOB_R = 33
KNOB_BOX = 84
TOP, BOT = 8, 558             # the black plates
RAIL = 565                    # the wood rail starts here
ROW0, PITCH, CELL = 42, 128, 126
PX0, PX1, GAP = 24, 1256, 14  # plates run from PX0 to PX1, with GAP of bare metal between two plates
IVORY = {"lfo_wave", "lfo_o1", "lfo_o2", "lfo_o3", "lfo_filt", "lfo_pw1", "lfo_pw2", "lfo_pw3", "octave"}      # the rest are grey


def K(pid, name): return (pid, "knob", name)
def W8(pid, name): return (pid, "wave", name)                      # three keys, one per wave; together they are one Q-Link
def KEYS(pid, name, labels): return (pid, "keys", name, labels)    # a choice as keys
def TOG(pid, name, label): return (pid, "toggle", name, label)


FEET = ["16'", "8'", "4'", "2'"]


def osc(n, last):
    return ("OSCILLATOR %d" % n, [KEYS("o%d_oct" % n, "OCTAVE", FEET), W8("o%d_wave" % n, "WAVEFORM"), K("o%d_pw" % n, "PULSE WIDTH"), last])


PAGES = [  # name, function key, sub page, [(column title, [controls])], help (column, title, lines)
    ("MAMMOTHZ", 0, 0, [
        ("MIXER", [K("mix1", "OSC 1"), K("mix2", "OSC 2"), K("mix3", "OSC 3"), K("noise", "NOISE")]),
        ("FILTER", [K("cutoff", "CUTOFF"), K("emph", "EMPHASIS"), K("contour", "CONTOUR"), KEYS("kbtrack", "KB TRACK", ["OFF", "1/3", "2/3", "FULL"])]),
        ("PERFORM", [K("glide", "GLIDE"), K("o2_freq", "OSC 2 FREQ"), K("mod_amt", "MOD AMOUNT"), K("volume", "VOLUME")]),
    ], []),
    ("OSC", 1, 0, [
        osc(1, TOG("sync", "HARD SYNC", "SYNC 2-1")),
        osc(2, K("o2_freq", "FREQUENCY")),
        osc(3, K("o3_freq", "FREQUENCY")),
        ("KEYBOARD", [TOG("o3_low", "OSC 3 LOW", "LOW"), TOG("o3_kbd", "OSC 3 KEYS", "KEYBOARD"), KEYS("octave", "OCTAVE", ["-1", "0", "+1"]), K("tune", "TUNE")]),
    ], []),
    ("CONTOURS", 2, 0, [
        ("FILTER CONTOUR", [K("f_a", "ATTACK"), K("f_d", "DECAY"), K("f_s", "SUSTAIN"), K("f_r", "RELEASE")]),
        ("LOUDNESS CONTOUR", [K("a_a", "ATTACK"), K("a_d", "DECAY"), K("a_s", "SUSTAIN"), K("a_r", "RELEASE")]),
        ("BOTH CONTOURS", [TOG("rtz", "RETURN TO ZERO", "ZERO"), TOG("uncond", "UNCONDITIONAL", "UNCOND"),
                           TOG("kfollow", "KEYBOARD FOLLOW", "FOLLOW"), TOG("release", "RELEASE", "RELEASE")]),
        ("TOUCH", [K("vel_f", "VEL > FILTER"), K("vel_a", "VEL > LEVEL"), K("contour", "FILTER AMOUNT"), K("prog_vol", "PROGRAM VOL")]),
    ], []),
    ("MOD", 3, 0, [
        ("VOICE SOURCE", [K("vm_osc3", "OSC 3"), K("vm_env", "CONTOUR"), TOG("vm_cont", "CONTOURED OSC 3", "SHAPED"), TOG("vm_inv", "INVERT", "INVERT")]),
        ("DESTINATION", [TOG("vm_o1", "OSC 1 FREQUENCY", "OSC 1"), TOG("vm_o2", "OSC 2 FREQUENCY", "OSC 2"),
                         TOG("vm_pw1", "PULSE WIDTH 1", "PW 1"), TOG("vm_pw2", "PULSE WIDTH 2", "PW 2")]),
        ("FILTER  ·  OSC 3", [TOG("vm_filt", "FILTER CUTOFF", "FILTER"), K("o3_freq", "OSC 3 FREQ"), W8("o3_wave", "OSC 3 WAVE"), TOG("o3_low", "OSC 3 LOW", "LOW")]),
    ], [(3, "PER VOICE", ["Each of the six voices has its", "own oscillator 3 and filter", "contour, so every note moves", "by itself.", "",
                          "CONTOURED: the contour sets", "how much of osc 3 comes in.", "INVERT: oscillator 3 upside", "down, and the shaping too."])]),
    ("MOD", 3, 1, [
        ("LFO", [K("lfo_rate", "RATE"), KEYS("lfo_wave", "WAVEFORM", ["~tri", "~saw", "~down", "~pulse", "S/H"]), K("mod_amt", "AMOUNT"), K("arp_sync", "ARP CLOCK")]),
        ("PITCH  ·  FILTER", [TOG("lfo_o1", "OSC 1", "OSC 1"), TOG("lfo_o2", "OSC 2", "OSC 2"), TOG("lfo_o3", "OSC 3", "OSC 3"), TOG("lfo_filt", "FILTER", "FILTER")]),
        ("PULSE WIDTH", [TOG("lfo_pw1", "PULSE WIDTH 1", "PW 1"), TOG("lfo_pw2", "PULSE WIDTH 2", "PW 2"), TOG("lfo_pw3", "PULSE WIDTH 3", "PW 3")]),
    ], [(3, "ONE LFO, ALL VOICES", ["AMOUNT is stored with the", "program. The mod wheel adds", "to it.", "",
                                    "The LFO rate also clocks the", "arpeggiator, unless ARP CLOCK", "is set to a note value: then it", "runs with the MPC."])]),
    ("PLAY", 4, 0, [
        ("GLIDE  ·  BEND", [TOG("glide_on", "GLIDE", "GLIDE"), K("glide", "GLIDE TIME"), K("bend", "BEND RANGE"), KEYS("octave", "OCTAVE", ["-1", "0", "+1"])]),
        ("KEYS", [TOG("mono", "MONO", "MONO"), K("voices", "MONO VOICES"), KEYS("prio", "MONO PRIORITY", ["LAST", "LOW", "HIGH"]), K("poly", "POLY MODE")]),
        ("CHORD  ·  ARPEGGIO", [KEYS("chord", "CHORD MEMORY", ["OFF", "BUILD", "PLAY"]), KEYS("arp", "ARPEGGIATOR", ["OFF", "UP", "DOWN", "UP/DN"]), TOG("latch", "LATCH", "LATCH"), TOG("multi", "MULTIPLE TRIGGER", "MULTI")]),
        ("CHARACTER", [K("vintage", "VINTAGE"), K("spread", "PAN SPREAD"), K("tune", "TUNE"), K("arp_sync", "ARP CLOCK")]),
    ], []),
    ("FX", 5, 0, [
        ("CHORUS", [K("cho_mix", "MIX"), K("cho_rate", "RATE")]),
        ("DELAY", [K("dly_mix", "MIX"), K("dly_time", "TIME"), K("dly_fbk", "FEEDBACK")]),
        ("REVERB", [K("rev_mix", "MIX"), K("rev_size", "SIZE"), K("rev_tone", "TONE")]),
        ("OUTPUT", [K("volume", "VOLUME"), K("prog_vol", "PROGRAM VOL"), K("vel_f", "VEL > FILTER"), K("vel_a", "VEL > LEVEL")]),
    ], []),
]


# which columns share a plate; bare metal between plates
PLATES = {"MAMMOTHZ": [[0], [1, 2], [3, 4]], "OSC": [[0, 1, 2], [3]], "CONTOURS": [[0, 1, 2], [3]], "MOD": [[0, 1, 2], [3]],
          "PLAY": [[0, 1], [2, 3]], "FX": [[0, 1, 2], [3]]}
SYSTEM = (24, 274)            # page 1: programs
VOICES = (288, 528)           # page 1: the 18 lamps
P1COLS = [(528, 768), (782, 1019), (1019, 1256)]


def spans(page):
    """x ranges of every column of a page, helper blocks included."""
    if page == "MAMMOTHZ":
        return [SYSTEM, VOICES] + P1COLS
    gaps = len(PLATES[page]) - 1
    w = (PX1 - PX0 - GAP * gaps) / 4.0
    out, x = [], PX0
    for plate in PLATES[page]:
        for _ in plate:
            out.append((int(round(x)), int(round(x + w))))
            x += w
        x += GAP
    return out


def plates(page):
    s = spans(page)
    return [(s[p[0]][0], TOP, s[p[-1]][1], BOT) for p in PLATES[page]]


def columns(page):
    return P1COLS if page == "MAMMOTHZ" else spans(page)


def block(page, c):
    a, b = columns(page)[c]
    return (a, TOP, b, BOT)


def cell(page, c, r):
    a, b = columns(page)[c]
    y = ROW0 + r * PITCH
    return (a + 4, y, b - 4, y + CELL)


def parts(q):
    """knob centre, name position (centre), value window of a knob cell."""
    x0, y0, x1, y1 = q
    return dict(knob=(x0 + 52, y0 + 66), name=((x0 + 104 + x1 - 8) / 2.0, y0 + 26), window=(x0 + 104, y0 + 42, x1 - 8, y0 + 92))


CAP = 48


def key_cells(q, n):
    """touch rectangles of n keys side by side: they share the whole cell"""
    x0, y0, x1, y1 = q
    w = (x1 - x0) / float(n)
    return [(int(round(x0 + i * w)), y0, int(round(x0 + (i + 1) * w)), y1) for i in range(n)]


def cap_at(t, toggle=False):
    """the cap and its lamp inside a touch rectangle; a lone switch stands where a knob would"""
    x0, y0, x1, y1 = t
    cx = x0 + 52 if toggle else (x0 + x1) // 2
    top = y0 + 46
    return (cx - CAP // 2, top, cx + CAP // 2, top + CAP), (cx, y0 + 34)


# ---- page 1: the program block ---------------------------------------------------------------------------------------
LED_WIN = (98, 44, 200, 108)
NAME_WIN1 = (36, 138, 262, 182)
PADX, PADY, PADW, PADH = 32, 192, 58.5, 90


def keypad():
    """[(parameter, word on the cap, small word under it, touch rectangle, cap rectangle)]"""
    out = []
    grid = [("key1", "1"), ("key2", "2"), ("key3", "3"), ("next", "A", "NEXT"), ("key4", "4"), ("key5", "5"), ("key6", "6"), ("prev", "B", "BACK"),
            ("key7", "7"), ("key8", "8"), ("key9", "9"), ("clear", "C", "CLEAR"), ("key0", "0", "", 2), None, ("enter", "ENTER", "", 2)]
    for i, k in enumerate(grid):
        if not k:
            continue
        r, c, n = i // 4, i % 4, k[3] if len(k) > 3 else 1
        x0, x1 = int(round(PADX + c * PADW)), int(round(PADX + (c + n) * PADW))
        y0 = PADY + r * PADH
        out.append((k[0], k[1], k[2] if len(k) > 2 else "", (x0, y0, x1, y0 + PADH), (x0 + 5, y0 + 8, x1 - 5, y0 + 56)))
    return out


# ---- the wood rail: name window and program keys (not on page 1), name plate -----------------------------------------
INSET = (396, 569, 844, 624)
NAME_WIN = (464, 575, 776, 618)
PREV = (402, 572, 458, 621)
NEXT = (782, 572, 838, 621)
PLATE = (938, 571, 1252, 622)
VROW, VPITCH = 42, 170


def lamp(v, o):
    """centre of the lamp of voice v (0..5), oscillator o (0..2) on page 1"""
    return (VOICES[0] + 72 + v * 30, VROW + o * VPITCH + 104)


def readouts(o):
    """octave and wave window of oscillator o on page 1"""
    x, y = VOICES[0], VROW + o * VPITCH
    return (x + 54, y + 28, x + 114, y + 74), (x + 124, y + 28, x + 230, y + 74)


LAMP_BOX = 40
