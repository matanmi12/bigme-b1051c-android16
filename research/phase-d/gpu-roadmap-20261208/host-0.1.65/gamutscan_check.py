#!/opt/homebrew/bin/python3.14
"""gamut_scan check (0.1.65): bake tables with tabtool (the real 0.1.65 block) for gscan 0 / 1 and compare. Items b, c, d, e of the Fix A task."""
import subprocess, sys, os, tempfile
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, "/private/tmp/claude-501/s/482405371213/scratchpad/blue")
import lib   # read-only use: tetra_v / nearest (mirror of the shim's pixel_tetra_lookup / nearest)
tmp = tempfile.mkdtemp(prefix="gscan_")
def bake(sat, con, bri, mode, oks, okn, gamut, lint, conb6, gscan, reps=1, thr=4):
    f = os.path.join(tmp, "t_%d_%d_%d_%d_%d_%d_%d.bin" % (sat, con, bri, mode, oks, gamut, gscan))
    r = subprocess.run([os.path.join(HERE, "tabtool"), f, *map(str, (sat, con, bri, mode, oks, okn, gamut, lint, conb6, gscan, thr, reps))], capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    ms = float(r.stderr.split("bake_ms_median=")[1].split()[0])
    u = np.fromfile(f, np.uint32).reshape(64, 64, 64)
    t = np.stack([u & 255, (u >> 8) & 255, (u >> 16) & 255], axis=-1).astype(np.uint8)
    return t, ms
LIVE = dict(sat=86, con=30, bri=0, mode=4, oks=60, okn=20, gamut=1, lint=1, conb6=1)
def pair(**kw):
    p = dict(LIVE); p.update(kw)
    a, ma = bake(**p, gscan=0); b, mb = bake(**p, gscan=1)
    return a, b, ma, mb
def blue_axis_monotone(t):
    v = np.arange(256); rgb = np.stack([np.zeros(256, int), np.zeros(256, int), v], axis=1)
    n = lib.nearest((t, True), rgb)[:, 2].astype(int); tt = lib.tetra_v((t, True), rgb)[:, 2].astype(int)
    return bool((np.diff(n) >= 0).all()), bool((np.diff(tt) >= 0).all()), n, tt
print("== (b) live settings: sat 86 contrast 30 brightness 0 mode 4 ok_sat 60 gamut 1 lut_interp 1 con_b6 1")
a, b, ma, mb = pair()
d = (a.astype(int) != b.astype(int)).any(axis=-1)
dm = np.abs(a.astype(int) - b.astype(int)).max(axis=-1)
idx = np.argwhere(d)
print("nodes changed: %d of %d; max change %d LSB, mean change over changed nodes %.2f (max-channel); r range %d..%d, g range %d..%d, b range %d..%d" % (
    d.sum(), d.size, dm.max(), dm[d].mean(), idx[:, 0].min(), idx[:, 0].max(), idx[:, 1].min(), idx[:, 1].max(), idx[:, 2].min(), idx[:, 2].max()))
print("  (table lattice indices 0..63)")
print("== (c) blue axis (0,0,b) b=0..255, monotone non-decreasing in B")
bad_before = []; bad_after = []; n = 0
for con in (30, 0, 10, 16, 20, 22, 40, 42, 50):
    for bri in (0, 10, 25):
        a2, b2, _, _ = pair(con=con, bri=bri)
        ma_n, ma_t, _, _ = blue_axis_monotone(a2); mb_n, mb_t, _, _ = blue_axis_monotone(b2)
        n += 1
        if not (ma_n and ma_t): bad_before.append((con, bri, ma_n, ma_t))
        if not (mb_n and mb_t): bad_after.append((con, bri, mb_n, mb_t))
print("settings checked: %d (contrast 0,10,16,20,22,30,40,42,50 x brightness 0,10,25, sat 86, rest live)" % n)
print("old bisection NOT monotone (con, bri, nearest_ok, tetra_ok): %s" % bad_before)
print("new scan NOT monotone: %s" % bad_after)
print("== (d) 50/50/50 (sat 50 con 50 bri 50 mode 4)")
a, b, _, _ = pair(sat=50, con=50, bri=50)
d = (a.astype(int) != b.astype(int)).any(axis=-1)
print("nodes changed: %d; max %d" % (d.sum(), np.abs(a.astype(int) - b.astype(int)).max() if d.any() else 0))
print("== (e) bake time, relative (Mac, 4 threads, median of 5 rebakes)")
for nm, kw in (("live", {}), ("50/50/50", dict(sat=50, con=50, bri=50))):
    p = dict(LIVE); p.update(kw)
    _, m0 = bake(**p, gscan=0, reps=5); _, m1 = bake(**p, gscan=1, reps=5)
    print("%s: old %.1f ms, new %.1f ms, ratio %.2f" % (nm, m0, m1, m1 / m0))
