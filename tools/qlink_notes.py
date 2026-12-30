#!/usr/bin/env python3
"""Turns every Q-Linked parameter of the real library while keys are played (the shared qlink_check plays no notes).
Run after tools/build_all.py:  python tools/qlink_notes.py"""
import json, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
HERE = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(HERE.parents[1] / "tools"))
import build as sdk_build

exe = HERE / "build" / "qlink_notes.exe"
subprocess.run(sdk_build.find_zig(None) + ["c++", "-O2", "-std=c++17", "-I", str(HERE.parents[1] / "framework"),
               str(HERE / "tools" / "qlink_notes.cpp"), "-o", str(exe)], check=True)
ids = re.findall(r'\{ "(\w+)",\s*"[^"]*",\s*K::', (HERE / "src" / "mz_params.h").read_text(encoding="utf8"))
params = json.loads((HERE / "build" / "params.json").read_text(encoding="utf8"))["params"]
used = {v for page in json.loads((HERE / "skins" / "Q-Links.json").read_text(encoding="utf8"))["Screen Mode Q-Links"]["map"]
        for v in page["Q-Links"].values() if v >= 0}


def around(n):
    """What has to be set before this parameter can be heard (values from 0 to 1)."""
    pulse = 4.0 / 7
    if n in ("o1_pw", "o2_pw", "o3_pw"):
        return {n[:2] + "_wave": pulse, "mix" + n[1]: 0.7}
    if n.startswith("o3_"):
        d = {"mix3": 0.7}
        if n in ("o3_low", "o3_kbd"):
            d.update(vm_osc3=0.6, vm_o1=1.0)
        d.pop(n, None)
        return d
    if n == "noise": return {}
    if n in ("vm_osc3", "vm_cont", "vm_inv"):
        d = dict(vm_osc3=0.7, vm_o1=1.0, f_a=0.6, o3_wave=1.0 / 7)
        d.pop(n, None)
        return d
    if n == "vm_env": return {"vm_o1": 1.0, "f_d": 0.6, "f_s": 0.2}
    if n.startswith("vm_"):
        return {"vm_osc3": 0.7, "vm_pw1": 0.0, "o1_wave": pulse if "pw1" in n else 2.0 / 7, "o2_wave": pulse if "pw2" in n else 2.0 / 7}
    if n.startswith("lfo_pw"):
        return {"o%s_wave" % n[-1]: pulse, "mod_amt": 0.6, "mix" + n[-1]: 0.7}
    if n == "lfo_o3": return {"mod_amt": 0.6, "mix3": 0.7}
    if n == "mod_amt": return {"lfo_filt": 1.0, "cutoff": 0.4, "lfo_rate": 0.6}
    if n == "uncond": return {"a_a": 0.6, "a_r": 0.7}
    if n.startswith("lfo_") or n == "mod_amt":
        d = {"mod_amt": 0.6, "lfo_o1": 1.0}
        d.pop(n, None)
        return d
    if n == "glide": return {"glide_on": 1.0}
    if n in ("voices", "prio", "multi"): return {"mono": 1.0}
    if n in ("latch", "arp_sync"): return {"arp": 1.0 / 3}
    if n.startswith("dly_") and n != "dly_mix": return {"dly_mix": 0.7, "dly_time": 0.0} if n != "dly_time" else {"dly_mix": 0.7}
    if n.startswith("rev_") and n != "rev_mix": return {"rev_mix": 0.7}
    if n == "cho_rate": return {"cho_mix": 0.8}
    if n == "contour": return {"cutoff": 0.4}
    if n in ("f_a", "f_d", "f_s", "f_r"): return {"cutoff": 0.35, "contour": 0.8}
    if n == "kbtrack": return {"cutoff": 0.4}
    if n == "vel_f": return {"cutoff": 0.45}
    return {}


# moves the sound, but not in the phrase this test plays
ALLOW = {"mod_amt": "the test pushes the mod wheel to 0.71 and amount plus wheel stops at full (probe: LFO amount)", "prio": "one key at a time in the test phrase: priority has nothing to choose",
         "multi": "one key at a time: nothing held to retrigger", "poly": "the modes only differ in which voice takes a key",
         "bend": "no bend wheel is moved in this test (probe: bend)", "glide_on": "needs two notes apart in time (probe: glide)",
         "rtz": "needs a key struck again during a release (probe: return to zero)",
         "uncond": "needs a key shorter than the attack (probe: unconditional)", "latch": "keys are held in the test",
         "release": "short release times in the test programs", "a_r": "the key is held for most of the test"}


def job(p):
    n = ids[p["index"]]
    r = subprocess.run([str(exe), str(HERE / "build" / "native" / "mammothz.dll"), str(p["index"])] +
                       ["%d=%.5f" % (ids.index(k), v) for k, v in around(n).items()], capture_output=True, text=True)
    return r.returncode, r.stdout.strip() or "LOOK  %s: no answer (exit %d)" % (n, r.returncode)


todo = [p for p in params if p["index"] in used]
look = 0
with ThreadPoolExecutor(2) as pool:
    for p, (code, text) in zip(todo, pool.map(job, todo)):
        # NOWHERE is only excused for the two switches that need a playing gesture this test does not make; the probe covers them
        why = ALLOW.get(ids[p["index"]]) if "NOWHERE" not in text or ids[p["index"]] in ("multi", "uncond") else None
        print(text + (" (allowed: %s)" % why if code and why else ""), flush=True)
        look += code != 0 and not why
print("qlink_notes: %d of %d to look at" % (look, len(todo)))
sys.exit(1 if look else 0)
