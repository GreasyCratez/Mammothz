"""Compile the engine probe and run its parts:  python tools/probe.py [part ...]   (default: core programs)
The programs' loudness goes to build/levels.txt (tools/bank.py --level)."""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
root = Path(__file__).resolve().parents[1]
sdk = Path(os.environ.get("MPC_SDK", root.parents[1])).resolve()
sys.path.insert(0, str(sdk / "tools"))
from build import find_zig
os.chdir(root)
Path("build/demos").mkdir(parents=True, exist_ok=True)
exe = root / "build" / ("probe" + (".exe" if os.name == "nt" else ""))
subprocess.run(find_zig(None) + ["c++", "-std=c++17", "-O2", "-I" + str(sdk / "framework"), "-o", str(exe), "tests/probe.cpp"], check=True)
if "--compile" in sys.argv:
    sys.exit(0)
parts = [a for a in sys.argv[1:] if not a.startswith("--")] or ["core", "programs"]
wav = ["--wav"] if "--wav" in sys.argv else []
def run(p):
    r = subprocess.run([str(exe), p] + wav, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return p, r.returncode, r.stdout.decode(errors="replace")
with ThreadPoolExecutor(max_workers=1 if "speed" in parts else 2) as ex:
    done = list(ex.map(run, parts))
for p, code, out in done:
    print(out.rstrip())
    if code:
        print("FAILED part", p, code)
bad = [p for p, code, _ in done if code]
print("probe: all checks passed" if not bad else "probe: %d parts failed" % len(bad))
sys.exit(bool(bad))
