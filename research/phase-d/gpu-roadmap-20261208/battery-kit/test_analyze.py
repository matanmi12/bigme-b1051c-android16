#!/usr/bin/env python3
"""Synthetic self-test for analyze.py (stdlib only): python3 test_analyze.py"""
import os
import random
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import analyze  # noqa: E402

ORDER = "I A B C D D C B A A B C D I".split()


def make(d, means_ma, sd_cell=8.0, unit_div=1000.0, seed=1, drift_ma_per_cell=0.0, break_cell=None):
    """means_ma: config -> true mean mA. Raw current_now = -mA*unit_div (uA by default). 150 s window, 0.5 s samples."""
    rnd = random.Random(seed)
    up = 1000.0
    for seq, name in enumerate(ORDER, 1):
        cm = means_ma[name] + rnd.gauss(0, sd_cell) + drift_ma_per_cell * seq
        t0, t1 = up, up + 150.0
        with open(os.path.join(d, "c%02d_%s.samp" % (seq, name)), "w") as f:
            t = up - 1.0
            while t < t1 + 1.0:
                i = -(cm + rnd.gauss(0, 60)) * unit_div
                idx = 0 if name == "D" else (20 if name == "C" else 37)
                f.write("%.2f %d %d %d %d %d\n" % (t, i, 4059000, idx, idx, 385000))
                t += 0.5
        busy = {"I": 0, "A": 3000, "B": 2500, "C": 2500, "D": 2500}[name]
        meta = ["cell=%s seq=%d mode=x boost=-1 valid=%d" % (name, seq, 0 if seq == break_cell else 1),
                "note=%s" % ("clock-not-as-expected" if seq == break_cell else ""),
                "t0_cs=%d" % round(t0 * 100), "t1_cs=%d" % round(t1 * 100), "reps=9", "replay_cs=1620 1620",
                "upd0=1000", "upd1=%d" % (1000 + (0 if name == "I" else 3900)),
                "ticks_comp=100 %d" % (100 + busy), "ticks_einkd=5 9", "ticks_sf=10 NA", "ticks_sys=1 2",
                "level0=80", "level1=79", "warmup=seen=3 moved=0"]
        open(os.path.join(d, "c%02d_%s.meta" % (seq, name)), "w").write("\n".join(meta) + "\n")
        up = t1 + 60


def run(means, **kw):
    with tempfile.TemporaryDirectory() as d:
        make(d, means, **kw)
        return analyze.analyze(d, kw.get("unit", "ua") if False else "ua")


def check(cond, msg):
    print(("PASS " if cond else "FAIL ") + msg)
    if not cond:
        check.failed += 1


check.failed = 0

# 1. no real difference: B/C/D equal A -> must say "NO DIFFERENCE" for all three
base = {"I": 600, "A": 1000, "B": 1000, "C": 1000, "D": 1000}
r = run(base, sd_cell=10, seed=3)
for n in "BCD":
    check("NO DIFFERENCE MEASURED" in r["configs"][n]["verdict"], "equal configs: %s -> %s" % (n, r["configs"][n]["verdict"][:60]))
check(abs(r["configs"]["A"]["mean_ma"] - 1000) < 40, "A mean ~1000 mA (%.1f)" % r["configs"]["A"]["mean_ma"])
check(r["configs"]["A"]["n"] == 3 and r["configs"]["I"]["n"] == 2, "repeat counts A=3 I=2")
check(abs(r["cells"][1]["cpu_comp"] - 100 * 3000 / (100 * 150)) < 0.01, "composer CPU %% = 20 (%.2f)" % r["cells"][1]["cpu_comp"])
check(abs(r["cells"][1]["upd_s"] - 26.0) < 0.01, "updates/s = 26 (%.2f)" % r["cells"][1]["upd_s"])
check(r["cells"][1]["cpu_sf"] is None, "NA ticks -> None")
check(abs(r["cells"][0]["mean_mw"] - 600 * 4.059) < 60, "idle power ~ mA*V (%.0f mW)" % r["cells"][0]["mean_mw"])

# 2. a clear 120 mA saving for D only
r = run({"I": 600, "A": 1000, "B": 1000, "C": 1000, "D": 880}, sd_cell=10, seed=4)
check("difference beyond" in r["configs"]["D"]["verdict"] and "less" in r["configs"]["D"]["verdict"], "D -120 mA detected: " + r["configs"]["D"]["verdict"][:70])
check("NO DIFFERENCE" in r["configs"]["B"]["verdict"], "B still equal")
check(abs(r["configs"]["D"]["delta_ma"] + 120) < 30, "D delta ~ -120 (%.1f)" % r["configs"]["D"]["delta_ma"])
check(abs(r["configs"]["D"]["delta_pct_net"] + 30) < 8, "D net-of-idle delta ~ -30%% (%.1f)" % r["configs"]["D"]["delta_pct_net"])

# 3. a small delta inside a large spread must not be called
r = run({"I": 600, "A": 1000, "B": 1015, "C": 1000, "D": 1000}, sd_cell=40, seed=5)
check("NO DIFFERENCE" in r["configs"]["B"]["verdict"], "15 mA inside 40 mA spread: " + r["configs"]["B"]["verdict"][:60])

# 4. unit flag: the same raw data read as mA gives 1000x the current, as uA the right one
with tempfile.TemporaryDirectory() as d:
    make(d, base, sd_cell=5, seed=6)
    a = analyze.analyze(d, "ua")["configs"]["A"]["mean_ma"]
    b = analyze.analyze(d, "ma")["configs"]["A"]["mean_ma"]
    check(abs(b / a - 1000) < 1, "unit flag scales 1000x (uA %.0f vs mA %.0f)" % (a, b))

# 5. an invalid cell is excluded and reported
with tempfile.TemporaryDirectory() as d:
    make(d, base, sd_cell=5, seed=7, break_cell=9)       # seq 9 = A repeat 2
    r = analyze.analyze(d)
    check(r["configs"]["A"]["n"] == 2 and any("c09_A" in w for w in r["warnings"]), "invalid cell excluded + warned")
    txt = analyze.render(r, "uA", "uV", 100)
    check("ASSUMED UNITS" in txt and "NO DIFFERENCE" in txt, "render states units and verdict")

# 6. drift compensation: mirrored order cancels a linear drift
r = run(base, sd_cell=3, seed=8, drift_ma_per_cell=2.0)
check("NO DIFFERENCE" in r["configs"]["D"]["verdict"], "linear drift does not fake a difference: " + r["configs"]["D"]["verdict"][:60])

# 7. CLI end-to-end
with tempfile.TemporaryDirectory() as d:
    make(d, base, sd_cell=5, seed=9)
    analyze.main([d, "--current-unit", "uA"])
    check(os.path.exists(os.path.join(d, "analysis.txt")), "analysis.txt written")

print("FAILED %d" % check.failed if check.failed else "ALL PASS")
sys.exit(1 if check.failed else 0)
