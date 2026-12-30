"""The 64 programs. Writes src/mz_programs.h.   python tools/bank.py [--level]
--level: take the loudness measured by tests/probe.cpp (build/levels.txt) into tools/bank_levels.json (program volume of
each program), then write the header again."""
import json, re, sys
from pathlib import Path
root = Path(__file__).resolve().parents[1]

src = (root / "src/mz_params.h").read_text(encoding="utf8")
src = src.replace("MZ_WAVES", '"OFF|TRI|SAW|TRI+SAW|PULSE|TRI+PUL|SAW+PUL|ALL"').replace("MZ_OCT", '"16\'|8\'|4\'|2\'"')
rows = re.findall(r'\{ "(\w+)",\s*"[^"]*",\s*K::(\w+),\s*(-?[\d.]+),\s*(-?[\d.]+),\s*(-?[\d.]+),\s*"[^"]*",\s*\d,\s*"([^"]*)",\s*(\w+) \}', src)
IDS = [r[0] for r in rows]
DEF = {r[0]: float(r[4]) for r in rows}
LOHI = {r[0]: (float(r[2]), float(r[3])) for r in rows}
NSOUND = IDS.index("prev")

W = dict(off=0, tri=1, saw=2, trisaw=3, pul=4, tripul=5, sawpul=6, all=7)
OCT = {16: 0, 8: 1, 4: 2, 2: 3}
SHORT = dict(o1="o1_wave", o2="o2_wave", o3="o3_wave", p1="o1_pw", p2="o2_pw", p3="o3_pw", f2="o2_freq", f3="o3_freq",
             m1="mix1", m2="mix2", m3="mix3", nz="noise", kt="kbtrack", cut="cutoff", res="emph", amt="contour",
             uni="uncond", kf="kfollow", rel="release", x3="vm_osc3", xe="vm_env", cont="vm_cont", inv="vm_inv",
             rate="lfo_rate", shape="lfo_wave", mod="mod_amt", low="o3_low", kbd="o3_kbd", sync="sync",
             gl="glide", vc="voices", vf="vel_f", va="vel_a", vin="vintage", spr="spread", ch="cho_mix", cr="cho_rate",
             dly="dly_mix", dt="dly_time", fb="dly_fbk", rev="rev_mix", size="rev_size", tone="rev_tone")


def P(name, o=(8, 8, 8), f="0 5 4 3", a="0 5 8 3", to=(), lfo=None, **kw):
    """o = octaves in feet; f / a = 'attack.decay.sustain.release' of the filter / amp contour;
    to = voice mod destinations; lfo = LFO destinations (replaces the default osc 1 + 2)."""
    v = dict(DEF)
    for i, ft in enumerate(o):
        v["o%d_oct" % (i + 1)] = OCT[ft]
    for pre, s in (("f", f), ("a", a)):
        for k, x in zip("adsr", s.split("/") if "/" in s else s.split()):
            v["%s_%s" % (pre, k)] = float(x)
    for d in to:
        v["vm_" + d] = 1
    if lfo is not None:
        for d in ("o1", "o2", "o3", "pw1", "pw2", "pw3", "filt"):
            v["lfo_" + d] = 1 if d in lfo else 0
    for k, x in kw.items():
        k = SHORT.get(k, k)
        if k.endswith("_wave") and k != "lfo_wave":
            x = W[x]
        assert k in v, (name, k)
        lo, hi = LOHI[k]
        assert lo <= x <= hi, (name, k, x)
        v[k] = x
    assert len(name) <= 16, name
    return name, v


ST = dict(mono=1)
BANK = [
    # ---- brass (8)
    P("Brass Herd", m1=5, m2=5, m3=4, f2=0.012, f3=-0.012, cut=3.6, res=1.6, amt=5.2, f="2.6 5.6 4.5 3", a="1.8 5 8.5 3", kt=2, vf=30),
    P("Tusk Fanfare", o=(8, 8, 4), m1=6, m2=5, m3=3, f2=0.02, cut=4.0, res=2.2, amt=5.0, f="2 5 4 2.6", a="1 4 8 2.6", vf=40),
    P("Slow Horns", m1=4.5, m2=4.5, m3=4.5, f2=0.015, f3=-0.015, cut=3.2, res=0.8, amt=4.6, f="4.6 6 5 4", a="3.8 5 9 4", ch=25),
    P("Stab Section", o=(8, 16, 8), m1=6, m2=6, m3=5, f2=0.01, o1="saw", o3="sawpul", p3=40, cut=3.4, res=2.6, amt=6.4, f="0.6 3.8 1.5 2", a="0 4.4 6 2", vf=50),
    P("Muted Bells", o=(8, 8, 8), o1="pul", o2="pul", o3="saw", p1=28, p2=34, m1=5, m2=5, m3=4, f3=0.02, cut=3.0, res=3.4, amt=5.6, f="1.6 4.4 2.6 2.4", a="1 4 8 2.4"),
    P("Winter March", o=(16, 8, 8), m1=6, m2=5, m3=5, f2=0.02, f3=-0.02, cut=4.4, res=1.0, amt=3.6, f="3 6 6 3.4", a="2.2 5 9 3.4", ch=30, rev=20),
    P("Bright Ivory", o=(8, 4, 4), o1="sawpul", p1=62, m1=5, m2=4, m3=3, f2=0.015, f3=-0.01, cut=5.0, res=1.2, amt=3.6, f="1.4 5 5 2.4", a="0.8 4 8 2.4"),
    P("Fifth Trumpets", m1=5, m2=4, m3=4, f2=0.875, f3=-0.015, cut=3.8, res=1.8, amt=4.8, f="2.4 5.4 4 3", a="1.6 4.5 8 3"),
    # ---- strings (8)
    P("Deep Strings", o=(8, 8, 4), m1=3.5, m2=3.5, m3=3, f2=0.018, f3=-0.016, cut=5.6, res=0.6, amt=1.2, f="4 6 7 5", a="4.4 6 9 5", ch=45, cr=3, spr=40, vin=30, rev=22),
    P("Pulse Orchestra", o1="pul", o2="pul", o3="pul", p1=35, p2=55, p3=72, m1=3.5, m2=3.5, m3=3.5, f2=0.014, f3=-0.014, cut=5.8, res=0.4, amt=0.8, a="4 6 9 4.6", f="4 6 7 4.6", lfo=("pw1", "pw2", "pw3"), mod=3.2, rate=4.0, spr=35, ch=30),
    P("High Wires", o=(4, 4, 2), m1=3.5, m2=3.5, m3=2.5, f2=0.02, f3=-0.018, cut=6.2, res=0.4, amt=0.6, a="3.6 6 9 5", f="3 6 8 5", ch=50, spr=50, rev=30, vin=25),
    P("Cello Hall", o=(16, 8, 8), o2="sawpul", p2=45, m1=4.5, m2=3.5, m3=3.5, f2=0.01, f3=-0.012, cut=4.2, res=1.4, amt=2.2, f="3.8 6 6 4", a="3.2 6 9 4", rate=5.7, mod=1.0, rev=24, spr=25),
    P("Glass Ensemble", o=(8, 4, 8), o1="trisaw", o2="tri", o3="saw", m1=4, m2=3.5, m3=2.5, f3=0.02, cut=6.4, res=1.6, amt=1.0, a="4.6 6 9 5.4", ch=55, cr=4, rev=34, size=70, spr=45),
    P("Octave Bowing", o=(16, 8, 4), m1=3.5, m2=3.5, m3=3, f2=0.012, f3=-0.012, cut=5.2, res=0.8, amt=1.6, f="3.6 6 7 4", a="3 6 9 4", ch=35, spr=30),
    P("Sweeping Bows", m1=4, m2=4, m3=3.5, f2=0.02, f3=-0.02, cut=3.4, res=3.2, amt=4.4, f="6.4 6.6 3 5", a="4.2 6 9 5.2", ch=35, spr=40, rev=28),
    P("Phantom Choir", o1="pul", o2="tri", o3="pul", p1=18, p3=14, m1=4, m2=4, m3=3, f2=0.015, f3=-0.015, cut=4.6, res=3.8, amt=0.6, a="4.4 6 9 5", f="4 6 8 5", mod=2.2, rate=5.8, lfo=("o1", "o3"), ch=40, rev=36, spr=45),
    # ---- bass (10)
    P("Floor Shaker", o=(16, 16, 16), m1=6.5, m2=6.5, m3=6, f2=0.008, f3=-0.008, cut=2.6, res=1.8, amt=4.8, f="0 4.6 2 2", a="0 5 8 1.6", mono=1, vc=2, kt=1),
    P("Round Mammal", o=(16, 16, 16), o1="tri", o2="tri", o3="pul", p3=50, m1=7, m2=6, m3=3, cut=3.4, res=0.8, amt=3.0, f="0 4.4 3 2", a="0 4.8 8.5 1.8", mono=1, vc=1),
    P("Rubber Trunk", o=(16, 8, 16), o1="pul", p1=30, m1=6, m2=5, m3=6, cut=2.2, res=5.4, amt=5.6, f="0 4 1 1.6", a="0 4.4 7 1.4", mono=1, vc=1, gl=1.4, glide_on=1, vf=40),
    P("Sub Glacier", o=(16, 16, 16), o1="saw", o2="pul", o3="tri", m1=4, m2=4, m3=8, f3=0, cut=2.8, res=0.6, amt=2.4, f="0 5.2 4 2.4", a="0 5 9 2.4", mono=1, vc=1, low=0),
    P("Grit Stomper", o=(16, 8, 16), m1=9, m2=9, m3=8, f2=0.012, f3=-0.01, cut=3.0, res=2.4, amt=4.2, f="0 4.2 2.4 2", a="0 5 8 1.6", mono=1, vc=1),
    P("Wide Low End", o=(16, 16, 8), m1=5, m2=5, m3=4, f2=0.02, f3=-0.02, cut=3.4, res=1.2, amt=3.6, f="0 4.8 3 2.4", a="0 5 8.5 2", mono=1, vc=4, spr=50),
    P("Sync Digger", o=(16, 8, 16), sync=1, f2=0.62, m1=3, m2=6, m3=5, cut=3.6, res=1.6, amt=4.6, f="0 4.6 2 2", a="0 5 8 1.8", mono=1, vc=1, xe=4.5, to=("o2",)),
    P("Short Pluck Bass", o=(16, 16, 8), o1="sawpul", p1=40, m1=6, m2=5, m3=3, cut=3.4, res=3.4, amt=5.4, f="0 4.2 1 2.4", a="0 5 4 2.4", vf=40, va=30),
    P("Hollow Tusk", o=(16, 8, 16), o1="pul", o2="pul", o3="pul", p1=50, p2=12, p3=50, m1=6, m2=3, m3=5, cut=3.6, res=2.0, amt=3.0, f="0 4.6 3 2", a="0 5 8 2", mono=1, vc=2),
    P("Acid Mastodon", o=(16, 16, 16), m1=7, m2=0, m3=0, cut=2.4, res=7.6, amt=5.8, f="0 3.8 0.5 1.4", a="0 4.6 6 1.4", mono=1, vc=1, gl=2.0, glide_on=1, vf=60, kt=1),
    # ---- lead: mono stacks (10)
    P("Stampede Lead", m1=5, m2=5, m3=5, f2=0.014, f3=-0.014, cut=5.0, res=2.6, amt=3.2, f="0 5 5 3", a="0 5 9 2.6", mono=1, vc=6, gl=1.6, glide_on=1, mod=0, dly=22),
    P("Single Horn", o=(8, 8, 4), m1=6, m2=5, m3=3, cut=4.8, res=3.2, amt=3.6, f="0.8 5 4 3", a="0.4 5 9 2.6", mono=1, vc=1, gl=2.2, glide_on=1, dly=18),
    P("Eighteen Strong", o=(16, 8, 4), m1=4, m2=4.5, m3=4, f2=0.02, f3=-0.022, cut=5.8, res=1.4, amt=2.4, f="0 5 6 3", a="0 5 9 3", mono=1, vc=6, spr=60, vin=35),
    P("Square Glider", o1="pul", o2="pul", o3="tri", p1=50, p2=50, m1=5, m2=4.5, m3=4, f2=0.016, cut=5.4, res=2.0, amt=1.6, f="0 5 6 3", a="0.6 5 9 3", mono=1, vc=2, gl=3.0, glide_on=1, mod=1.2, rate=5.9, dly=28, fb=38),
    P("Fifth Charge", m1=5, m2=5, m3=4, f2=0.875, f3=0.0, o=(8, 8, 16), cut=5.2, res=2.4, amt=3.0, f="0 5 5 3", a="0 5 9 2.6", mono=1, vc=4, dly=16),
    P("Screaming Ivory", o=(4, 4, 8), m1=8, m2=8, m3=7, f2=0.02, f3=-0.015, cut=6.4, res=3.0, amt=2.0, f="0 4.8 6 3", a="0 5 9 2.4", mono=1, vc=2, mod=1.4, rate=5.8, dly=24),
    P("Whistle Peak", o1="tri", o2="off", o3="off", o=(4, 4, 4), m1=3, m2=0, m3=0, cut=4.4, res=8.6, kt=3, amt=0, a="2 5 9 3.4", mono=1, vc=1, gl=2.0, glide_on=1, mod=1.2, rate=5.8, lfo=("o1", "filt"), dly=30, rev=25),
    P("Sync Charger", sync=1, o1="saw", o2="saw", f2=0.5, m1=2, m2=7, m3=0, cut=6.6, res=1.8, amt=1.0, a="0 5 9 2.6", xe=6.2, to=("o2",), f="1 5.6 3 3", mono=1, vc=1, dly=22),
    P("Low Priority", o=(16, 8, 8), m1=5.5, m2=5, m3=5, f2=0.012, f3=-0.012, cut=4.2, res=3.6, amt=3.8, f="0 4.6 4 2.4", a="0 5 9 2", mono=1, vc=3, prio=1, multi=1),
    P("Velvet Solo", o1="trisaw", o2="tri", o3="trisaw", m1=4, m2=4, m3=3, f2=0.012, f3=-0.012, cut=4.6, res=1.0, amt=2.2, f="3 5 6 4", a="2.4 5 9 3.6", mono=1, vc=2, gl=2.6, glide_on=1, mod=1.0, rate=5.7, rev=30),
    # ---- pad (8)
    P("Tundra Pad", m1=3.5, m2=3.5, m3=3.5, f2=0.02, f3=-0.022, o=(8, 8, 16), cut=4.0, res=2.0, amt=2.6, f="6 7 5 6", a="5.4 6 9 6", spr=60, ch=40, rev=35, size=72),
    P("Warm Fur", o1="trisaw", o2="trisaw", o3="tri", m1=4, m2=4, m3=4, o=(8, 8, 16), f3=0.0, cut=3.8, res=0.8, amt=1.8, f="4.4 6 6 5", a="4 6 9 5.4", spr=30, ch=30),
    P("Slow Thaw", o1="pul", o2="saw", o3="pul", p1=20, p3=80, m1=3.5, m2=3.5, m3=3.5, f2=0.014, f3=-0.014, cut=2.8, res=4.2, amt=5.0, f="7 7 4 6", a="4.8 6 9 6", mod=2.4, rate=1.4, lfo=("pw1", "pw3"), rev=30, spr=40),
    P("Night Migration", m1=3.5, m2=3.5, m3=3, f2=0.625, f3=-0.015, o=(8, 8, 8), cut=4.4, res=2.6, amt=1.6, f="5 6 5 6", a="5.4 6 9 6.4", mod=2.0, rate=2.2, shape=0, lfo=("filt",), dly=30, dt=5, rev=40, spr=55),
    P("Air Over Ice", o1="tri", o2="tri", o3="saw", o=(8, 4, 8), m1=5, m2=4, m3=1.6, nz=2.4, f2=0.02, cut=6.0, res=1.4, amt=0.8, a="5 6 9 6", rev=45, size=80, spr=50, ch=30),
    P("Breathing Ice", m1=4, m2=4, m3=3, f2=0.016, f3=-0.012, cut=3.2, res=5.0, amt=1.0, f="4 6 6 5", a="3.8 6 9 5.4", mod=4.0, rate=1.0, lfo=("filt",), ch=35, rev=30, spr=45),
    P("Old Recording", m1=4, m2=4, m3=3.5, f2=0.022, f3=-0.026, cut=4.2, res=0.6, amt=1.4, a="3 6 9 4", f="3 6 7 4", vin=90, nz=0.8, mod=0.5, rate=2.6, lfo=("o1", "o2", "o3"), rev=18),
    P("Dark Expanse", o=(16, 16, 8), m1=4.5, m2=4.5, m3=3.5, f2=0.012, f3=-0.015, cut=2.8, res=1.6, amt=2.2, f="6.6 7 5 6.4", a="4.6 6 9 6.6", spr=40, rev=38),
    # ---- keys (10)
    P("Ivory Keys", o=(8, 4, 8), o1="pul", o2="tri", o3="saw", p1=30, m1=5, m2=4, m3=2, cut=4.6, res=1.4, amt=3.8, f="0 5 1.8 3.6", a="0 5.6 2 3.6", vf=50, va=50, f3=0.01),
    P("Clav Gallop", o=(8, 8, 4), o1="pul", o2="pul", o3="pul", p1=12, p2=20, p3=16, m1=6, m2=5, m3=4, cut=4.2, res=3.0, amt=4.8, f="0 3.6 1 1.2", a="0 4.4 3 1.2", vf=60, va=40),
    P("Bone Organ", o=(16, 8, 4), o1="tri", o2="tri", o3="tri", m1=4, m2=4, m3=4, f2=0.004, f3=-0.004, cut=7.0, res=0, amt=0, a="0 5 10 0.8", f="0 5 10 1", ch=40, cr=7, mod=0.6, rate=6.2, rel=0),
    P("Reed Organ", o=(8, 4, 2), o1="pul", o2="pul", o3="tri", p1=50, p2=50, m1=3.5, m2=3, m3=3, cut=6.0, res=0.6, amt=0, a="0 5 10 1.4", ch=35, cr=6),
    P("Tine Memory", o=(8, 4, 8), o1="tri", o2="tri", o3="pul", p3=10, m1=6, m2=2.4, m3=1.6, f3=0.004, cut=4.8, res=1.0, amt=3.0, f="0 5.4 1 4", a="0 6 0 4", vf=55, va=60, ch=30, rev=18),
    P("Harpsi Herd", o=(8, 4, 8), o1="pul", o2="pul", o3="saw", p1=10, p2=8, m1=5, m2=4.5, m3=2.5, f2=0.01, cut=5.8, res=1.0, amt=2.0, f="0 5.6 3 3", a="0 6 3 2.6", va=30, rev=16),
    P("Soft Mallet", o1="tri", o2="tri", o3="tri", o=(8, 4, 2), f3=0.625, m1=7, m2=3, m3=1.4, cut=5.0, res=0.6, amt=2.6, f="0 4.4 0 4", a="0 5 0 4", vf=30, va=60, rev=30),
    P("Funk Comp", o=(8, 8, 16), o2="pul", p2=26, m1=5, m2=5, m3=4, f2=0.01, cut=2.6, res=5.6, amt=5.6, f="0.4 3.6 2 1.6", a="0 4.4 7 1.6", vf=70),
    P("Chorus Piano", o=(8, 8, 4), o1="sawpul", o2="saw", o3="tri", p1=18, m1=5, m2=3.5, m3=2.5, f2=0.015, cut=4.4, res=1.2, amt=3.2, f="0 5.6 2 3", a="0 6 2.4 3", vf=50, va=50, ch=55, cr=3.5),
    P("Arp Carousel", o=(8, 8, 4), m1=5, m2=4, m3=3, f2=0.012, f3=-0.01, cut=3.8, res=3.4, amt=4.2, f="0 4.6 2 3", a="0 5 6 3.4", arp=3, latch=0, arp_sync=4, dly=34, dt=3, fb=42),
    # ---- sync + osc 3 effects (10)
    P("Sync Roar", sync=1, f2=0.3, m1=2, m2=8, m3=0, cut=6.4, res=2.0, amt=1.4, xe=7.4, to=("o2",), f="3.4 6 2 3", a="0 5 9 2.8"),
    P("Sync Wheel", sync=1, f2=0.75, m1=2.5, m2=7, m3=0, o=(8, 8, 8), cut=6.8, res=1.0, amt=0.6, mod=3.4, rate=3.2, lfo=("o2",), a="0 5 9 2.6"),
    P("Ring Of Ice", x3=5.4, to=("o1", "o2"), o=(8, 8, 4), o1="tri", o2="tri", o3="tri", f3=0.45, m1=5, m2=4, m3=0, cut=6.2, res=1.0, amt=1.0, a="0 6 0 4.4", f="0 6 3 4", rev=34, va=40),
    P("Metal Tusks", x3=6.8, cont=1, to=("o1",), o=(8, 8, 2), o1="tri", o3="tri", f3=0.22, m1=6, m2=0, m3=0, cut=5.8, res=2.0, amt=2.0, f="0 4.8 0 4", a="0 5.6 0 4", rev=25, o2="off"),
    P("Growl Engine", x3=4.2, to=("filt",), o=(16, 16, 16), o3="saw", f3=0.0, m1=6, m2=6, m3=2, f2=0.015, cut=3.6, res=5.0, amt=2.6, f="0 5 5 3", a="0 5 9 2.4", mono=1, vc=1),
    P("Falling Glass", x3=5.0, cont=1, inv=1, to=("o1", "pw2"), o=(4, 8, 4), o1="tri", o2="pul", o3="tri", f3=0.8, m1=4.5, m2=4, m3=0, cut=6.0, res=2.4, f="3 6 0 4", a="0 6 2 5", amt=1.0, dly=35, dt=3, fb=50, rev=30),
    P("Slow Wobble", low=1, x3=4.4, to=("filt", "pw1", "pw2"), o1="pul", o2="pul", o3="tri", o=(8, 16, 8), f3=-0.3, m1=5, m2=5, m3=0, cut=3.4, res=4.6, amt=1.0, a="1 5 9 3.4", spr=30),
    P("Steps Of Stone", o=(8, 8, 8), shape=4, rate=6.6, mod=7.0, lfo=("filt",), m1=5, m2=5, m3=4, f2=0.014, cut=4.0, res=6.2, amt=0.6, a="0 5 9 3", dly=30, dt=2, fb=45),
    P("Launch Siren", kbd=0, f3=0.0, shape=0, o1="saw", o2="pul", o3="off", m1=5, m2=5, m3=0, mod=5.0, rate=2.4, lfo=("o1", "o2", "filt"), xe=5.6, to=("o1", "o2"), cut=4.6, res=4.0, f="7 7 0 6", a="1 5 9 5", dly=30, rev=30),
    P("Surf And Static", o1="off", o2="off", o3="off", m1=0, m2=0, m3=0, nz=7.5, cut=3.0, res=6.6, amt=4.4, f="6 7 2 6", a="5 6 8 6", mod=3.0, rate=1.0, lfo=("filt",), rev=40, spr=60),
]
assert len(BANK) == 64, len(BANK)
assert len({n for n, _ in BANK}) == 64

levels_file = root / "tools/bank_levels.json"
levels = json.loads(levels_file.read_text()) if levels_file.exists() else {}
if "--level" in sys.argv:
    target = -16.8
    for line in (root / "build/levels.txt").read_text(encoding="utf8").splitlines():
        name, rms, peak = line.split("\t")
        cur = levels.get(name, 7.0)
        # program volume is a square law: gain = (v / 7)^2
        gain_db = target - float(rms)
        gain_db = min(gain_db, -0.1 - float(peak))       # the output limiter tops out at 0.99
        v = max(1.0, min(10.0, cur * 10 ** (gain_db / 40.0)))
        levels[name] = round(v, 2)
    levels_file.write_text(json.dumps(levels, indent=1) + "\n", encoding="utf8")

out = ["// mz_programs.h - written by tools/bank.py, do not edit.", "// SPDX-License-Identifier: MIT", "#pragma once", "",
       "namespace mm {", "", "constexpr int kNumPrograms = 64;",
       "struct ProgramData { const char* name; float v[kNumSound]; };", "", "inline const ProgramData kPrograms[kNumPrograms] = {"]
for name, v in BANK:
    v["prog_vol"] = levels.get(name, 7.0)
    out.append('    { "%s", { %s } },' % (name, ", ".join("%g" % v[i] for i in IDS[:NSOUND])))
out += ["};", "", "}  // namespace mm", ""]
(root / "src/mz_programs.h").write_text("\n".join(out), encoding="utf8", newline="\n")
print("bank: %d programs, %d values each" % (len(BANK), NSOUND))
