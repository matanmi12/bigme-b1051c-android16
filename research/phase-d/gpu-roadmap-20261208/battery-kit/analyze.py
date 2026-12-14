#!/usr/bin/env python3
"""Analyse a batt_run.sh result directory (python3 stdlib only).

usage: analyze.py RESULT_DIR [--current-unit uA|mA|nA] [--voltage-unit uV|mV] [--hz 100] [--out FILE]

ASSUMPTIONS (all flags):
  --current-unit  unit of /sys/class/power_supply/battery/current_now. DEFAULT uA: the preflight showed -1116900 with
                  4059000 for voltage_now (uV), which reads as -1116.9 mA / 4.059 V. NOT verified against a known load.
                  If every number looks 1000x off, rerun with --current-unit mA or nA.  Sign is ignored (|I|).
  --voltage-unit  unit of voltage_now, default uV.
  --hz            kernel CLK_TCK for /proc/<pid>/stat ticks, default 100.
Files per cell (written by batt_run.sh): cNN_<X>.meta, cNN_<X>.samp, params.txt.
Samples: "<uptime s> <current_now> <voltage_now> <custom_boost node idx> <current_freqency idx> <kHz>".
"""
import glob
import math
import os
import re
import statistics as st
import sys

CUR_FACTOR = {"dua": 1e-4, "ua": 1e-3, "ma": 1.0, "na": 1e-6}     # raw -> mA
VOLT_FACTOR = {"uv": 1e-6, "mv": 1e-3}                # raw -> V
CONFIGS = {"I": "idle", "A": "A  CPU", "B": "B  GPU boost -1", "C": "C  GPU boost 20", "D": "D  GPU boost 0"}


def parse_meta(path):
    d = {}
    for line in open(path, errors="replace"):
        for tok in re.findall(r"(\w+)=(\S*)", line.strip()):
            d[tok[0]] = tok[1]
        # values with spaces: "ticks_comp=1 2", "note=a b", "replay_cs=1 2", "warmup=seen=.. moved=.."
        m = re.match(r"(ticks_\w+)=(\S+) (\S+)$", line.strip())
        if m:
            d[m.group(1)] = (m.group(2), m.group(3))
        m = re.match(r"note=(.*)$", line.strip())
        if m:
            d["note"] = m.group(1)
        m = re.match(r"replay_cs=(.*)$", line.strip())
        if m:
            d["replay_cs"] = m.group(1)
    return d


def to_int(x):
    try:
        return int(x)
    except (TypeError, ValueError):
        return None


def clock_share(vals):
    vals = [v for v in vals if v not in ("NA", "")]
    if not vals:
        return {}
    n = len(vals)
    out = {}
    for v in vals:
        out[v] = out.get(v, 0) + 1
    return {k: c / n for k, c in sorted(out.items(), key=lambda kv: -kv[1])}


def fmt_share(sh, top=4):
    return " ".join("%s:%d%%" % (k, round(100 * v)) for k, v in list(sh.items())[:top]) or "n/a"


def analyze_cell(meta_path, cur_f, volt_f, hz):
    base = meta_path[:-5]
    m = parse_meta(meta_path)
    cell = {"name": m.get("cell", "?"), "seq": to_int(m.get("seq")), "valid": m.get("valid") == "1",
            "note": m.get("note", ""), "file": os.path.basename(base)}
    t0, t1 = to_int(m.get("t0_cs")), to_int(m.get("t1_cs"))
    if not cell["valid"] or not t0 or not t1 or t1 <= t0:
        cell["valid"] = False
        return cell
    t0, t1 = t0 / 100.0, t1 / 100.0
    dur = t1 - t0
    cur, pw, nidx, cidx, sraw = [], [], [], [], 0
    sample_path = base + ".samp"
    for line in open(sample_path, errors="replace"):
        f = line.split()
        if len(f) < 6:
            continue
        try:
            t = float(f[0])
        except ValueError:
            continue
        if t < t0 or t > t1:
            continue
        i_raw, v_raw = to_int(f[1]), to_int(f[2])
        if i_raw is None or v_raw is None:
            continue
        sraw += i_raw > 0
        i_ma = abs(i_raw) * cur_f
        cur.append(i_ma)
        pw.append(i_ma * v_raw * volt_f)      # mA * V = mW
        nidx.append(f[3])
        cidx.append(f[4])
    if len(cur) < 3:
        cell["valid"] = False
        cell["note"] += " too-few-samples(%d)" % len(cur)
        return cell
    cell.update(dur=dur, n=len(cur), mean_ma=st.mean(cur), med_ma=st.median(cur), mean_mw=st.mean(pw),
                med_mw=st.median(pw), pos_frac=sraw / len(cur), clk_actual=clock_share(cidx),
                clk_node=clock_share(nidx))
    u0, u1 = to_int(m.get("upd0")), to_int(m.get("upd1"))
    cell["upd_s"] = (u1 - u0) / dur if (u0 is not None and u1 is not None and u0 >= 0 and u1 >= u0) else None
    for key in ("comp", "einkd", "sf", "sys"):
        tk = m.get("ticks_" + key)
        v = None
        if isinstance(tk, tuple):
            a, b = to_int(tk[0]), to_int(tk[1])
            if a is not None and b is not None and b >= a:
                v = 100.0 * (b - a) / (hz * dur)       # % of ONE core
        cell["cpu_" + key] = v
    cell["level0"], cell["level1"] = m.get("level0"), m.get("level1")
    cell["warmup"] = m.get("warmup", "")
    return cell


def mean_sd(xs):
    if not xs:
        return None, None
    return st.mean(xs), (st.stdev(xs) if len(xs) > 1 else None)


def analyze(d, current_unit="ua", voltage_unit="uv", hz=100):
    cur_f, volt_f = CUR_FACTOR[current_unit.lower()], VOLT_FACTOR[voltage_unit.lower()]
    cells = [analyze_cell(p, cur_f, volt_f, hz) for p in sorted(glob.glob(os.path.join(d, "c*_*.meta")))]
    res = {"cells": cells, "configs": {}, "warnings": [], "lines": []}
    by = {}
    for c in cells:
        if c["valid"]:
            by.setdefault(c["name"], []).append(c)
    for c in cells:
        if not c["valid"]:
            res["warnings"].append("excluded %s: %s" % (c["file"], c["note"] or "invalid"))
        elif c["pos_frac"] > 0.5:
            res["warnings"].append("%s: most current_now samples are POSITIVE (charging sign?); |I| used anyway" % c["file"])
    for name, cs in by.items():
        mean_cell = [c["mean_ma"] for c in cs]
        pw_cell = [c["mean_mw"] for c in cs]
        m, sd = mean_sd(mean_cell)
        res["configs"][name] = {"n": len(cs), "mean_ma": m, "sd_ma": sd, "min_ma": min(mean_cell), "max_ma": max(mean_cell),
                                "mean_mw": st.mean(pw_cell), "per_cell": mean_cell}
    idle = res["configs"].get("I")
    idle_ma = idle["mean_ma"] if idle else None
    idle_drift = None
    if idle and idle["n"] >= 2:
        idle_drift = abs(idle["per_cell"][0] - idle["per_cell"][-1])
    res["idle_ma"], res["idle_drift_ma"] = idle_ma, idle_drift
    A = res["configs"].get("A")
    for name, c in res["configs"].items():
        c["net_ma"] = (c["mean_ma"] - idle_ma) if idle_ma is not None else None
        if A and name not in ("A", "I"):
            delta = c["mean_ma"] - A["mean_ma"]
            c["delta_ma"] = delta
            c["delta_pct"] = 100.0 * delta / A["mean_ma"] if A["mean_ma"] else None
            a_net = A.get("net_ma")
            c["delta_pct_net"] = 100.0 * delta / a_net if (a_net and a_net > 0) else None
            if c["sd_ma"] is None or A["sd_ma"] is None:
                c["noise_ma"] = None
                c["verdict"] = "cannot judge: fewer than 2 valid repeats"
            else:
                noise = math.sqrt(c["sd_ma"] ** 2 + A["sd_ma"] ** 2)
                if idle_drift is not None:
                    noise = max(noise, idle_drift)
                c["noise_ma"] = noise
                if abs(delta) <= noise:
                    c["verdict"] = "NO DIFFERENCE MEASURED (|delta| %.1f mA <= repeat spread %.1f mA)" % (abs(delta), noise)
                else:
                    c["verdict"] = "difference beyond repeat spread: %s uses %.1f mA %s than A (spread %.1f mA)" % (
                        name, abs(delta), "less" if delta < 0 else "more", noise)
    return res


def render(res, current_unit, voltage_unit, hz):
    L = []
    L.append("ASSUMED UNITS: current_now = %s, voltage_now = %s, CLK_TCK = %d (flags --current-unit/--voltage-unit/--hz; "
             "unit NOT verified on the device)" % (current_unit, voltage_unit, hz))
    L.append("")
    L.append("Per cell (window = measured window only; CPU % = of ONE core; clock = actual GPU OPP index share / einkd node share)")
    L.append("%-9s %5s %7s %7s %8s %6s %6s %6s %6s %6s  %s" % ("cell", "valid", "mean_mA", "med_mA", "mean_mW", "upd/s", "comp%", "einkd%", "sf%", "sys%", "clock(actual) | node"))
    for c in res["cells"]:
        if not c["valid"]:
            L.append("%-9s %5s  %s" % (c["file"], "NO", c["note"]))
            continue
        f = lambda v, p=1: ("%.*f" % (p, v)) if v is not None else "n/a"
        L.append("%-9s %5s %7.1f %7.1f %8.1f %6s %6s %6s %6s %6s  %s | %s" % (
            c["file"], "yes", c["mean_ma"], c["med_ma"], c["mean_mw"], f(c["upd_s"]), f(c["cpu_comp"]), f(c["cpu_einkd"]),
            f(c["cpu_sf"]), f(c["cpu_sys"]), fmt_share(c["clk_actual"]), fmt_share(c["clk_node"])))
    L.append("")
    L.append("Per config (mean of cell means +- sample stdev over repeats, [min..max])")
    for name in "IABCD":
        c = res["configs"].get(name)
        if not c:
            continue
        sd = "n/a" if c["sd_ma"] is None else "%.1f" % c["sd_ma"]
        net = "n/a" if c["net_ma"] is None else "%.1f" % c["net_ma"]
        L.append("%-16s n=%d  %.1f +- %s mA [%.1f..%.1f]  %.0f mW  net of idle %s mA" % (
            CONFIGS[name], c["n"], c["mean_ma"], sd, c["min_ma"], c["max_ma"], c["mean_mw"], net))
    if res["idle_ma"] is not None:
        L.append("idle drift first vs last idle cell: %s mA (used as a noise floor)" % (
            "n/a" if res["idle_drift_ma"] is None else "%.1f" % res["idle_drift_ma"]))
    L.append("")
    L.append("Delta vs A (CPU)")
    for name in "BCD":
        c = res["configs"].get(name)
        if not c or "delta_ma" not in c:
            continue
        pn = "n/a" if c["delta_pct_net"] is None else "%+.1f%%" % c["delta_pct_net"]
        L.append("%-16s %+.1f mA  (%+.1f%% of A gross, %s of A net of idle)  -> %s" % (
            CONFIGS[name], c["delta_ma"], c["delta_pct"] if c["delta_pct"] is not None else float("nan"), pn, c["verdict"]))
    L.append("")
    L.append("Caveat: 3 repeats per config give a rough stdev; the mirrored order (ABCD DCBA ABCD) cancels linear drift of "
             "battery voltage/temperature but not everything. Gross figures include screen + front light + radios.")
    for w in res["warnings"]:
        L.append("WARNING: " + w)
    return "\n".join(L)


def main(argv):
    args = list(argv)
    opts = {"current-unit": "uA", "voltage-unit": "uV", "hz": "100", "out": None}
    d = None
    while args:
        a = args.pop(0)
        if a.startswith("--") and a[2:] in opts:
            opts[a[2:]] = args.pop(0)
        elif d is None:
            d = a
        else:
            sys.exit("unexpected arg " + a)
    if not d or not os.path.isdir(d):
        sys.exit(__doc__)
    if opts["current-unit"].lower() not in CUR_FACTOR or opts["voltage-unit"].lower() not in VOLT_FACTOR:
        sys.exit("bad unit; current: uA|mA|nA, voltage: uV|mV")
    hz = int(opts["hz"])
    res = analyze(d, opts["current-unit"], opts["voltage-unit"], hz)
    if not res["cells"]:
        sys.exit("no cNN_*.meta files in " + d)
    text = render(res, opts["current-unit"], opts["voltage-unit"], hz)
    print(text)
    out = opts["out"] or os.path.join(d, "analysis.txt")
    with open(out, "w") as fh:
        fh.write(text + "\n")
    return res


if __name__ == "__main__":
    main(sys.argv[1:])
