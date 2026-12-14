#!/opt/homebrew/bin/python3.14
"""host_dither_check (0.1.65, host-0.1.65: block of work/shim/release/hwcshim-0.1.65.cpp): bit-compare the lab10 CPU colour pass with smooth 2 against the Python reference of the dither report.

  python3.14 host_dither_check.py            builds host/ (host/build.sh), runs host/dcheck dump, verifies every commit, prints a summary; exit 0 = all exact
  python3.14 host_dither_check.py --time     also runs the Mac timing of smooth 1 vs smooth 2 (host/dcheck time)

Reference (REPORT.md section 5 / dither_cfa_mask.frag / test_shader_ref.py): per channel b = v // 17, r = v - 17 b, up = 512 r > 17 (2 m + 1), out = 17 (b + up), the SAME mask
value m for R, G, B, m = mask[y % 255, x % 255] with the 255 x 255 bytes of dither/masks/bn255cfa_a4.r8; alpha passes through. Expected buffer per commit: kind 2 (smooth 2 in
mode 177 / 180) -> ref(g_cproc); every other commit (modes 178 / 179 / 4 / ..., smooth 0) -> g_cproc unchanged (no shim dither); kind 1 (Floyd-Steinberg) is only checked for the
16-level value set. The whole 2480 x 1860 buffer is compared, so rows that did not change in this commit (but sit in a commit buffer that was last filled by another kind) count too.
"""
import os, subprocess, sys, time, shutil, tempfile
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
DITH = os.path.join(HERE, "..", "dither")
LAB10_MASK = os.path.join(HERE, "..", "..", "..", "..", "work", "shim", "lab10", "bn255cfa_a4.r8")
W, H = 2480, 1860

def load_mask(path):
    d = np.fromfile(path, dtype=np.uint8)
    assert d.size == 255 * 255
    return d.reshape(255, 255)

def ref_dither(frame, mask):
    """frame: (H, W, 4) uint8; returns (H, W, 4) uint8."""
    h, w = frame.shape[:2]
    m = mask[(np.arange(h)[:, None] % 255), (np.arange(w)[None, :] % 255)].astype(np.int32)[..., None]
    v = frame[..., :3].astype(np.int32)
    b = v // 17; r = v - 17 * b
    up = (512 * r > 17 * (2 * m + 1)).astype(np.int32)
    out = frame.copy()
    out[..., :3] = (17 * (b + up)).astype(np.uint8)
    return out

def cross_check_report(mask):
    """Bind this reference to the report's own code (cands.mask_quant) on a crop, when it can be imported."""
    try:
        sys.path.insert(0, DITH)
        import cands as K   # noqa
        mk = K.mask_u8("bn255cfa_a4")
        assert (mk == mask).all(), "report mask differs from the r8 file"
        rng = np.random.default_rng(5)
        img = rng.integers(0, 256, (60, 300, 3)).astype(np.uint8); img[:5] = 255; img[5:10] = 0
        rep = K.mask_quant(img, K.thresholds(mk, 60, 300))
        f4 = np.concatenate([img, np.full((60, 300, 1), 255, np.uint8)], axis=2)
        mine = ref_dither(f4, mask)[..., :3]
        ok = bool((mine == rep).all())
        return "cross-check vs dither/cands.py mask_quant on a 60x300 crop: %s" % ("identical" if ok else "DIFFERENT")
    except Exception as e:   # noqa
        return "cross-check vs dither/cands.py not possible (%s: %s)" % (type(e).__name__, e)

def main():
    mask = load_mask(os.path.join(DITH, "masks", "bn255cfa_a4.r8"))
    own = LAB10_MASK
    same_file = open(own, "rb").read() == open(os.path.join(DITH, "masks", "bn255cfa_a4.r8"), "rb").read()
    print("mask: lab10/bn255cfa_a4.r8 (and the one compiled into 0.1.65, see below) identical to dither/masks/bn255cfa_a4.r8: %s" % same_file)
    print(cross_check_report(mask))
    # exhaustive rule check: all 256 values x all 256 mask values against the float definition and the threshold form the NEON code uses
    v = np.arange(256)[:, None]; mm = np.arange(256)[None, :]
    b = v // 17; r = v - 17 * b
    up = 512 * r > 17 * (2 * mm + 1)
    thr = (17 * (2 * np.arange(256) + 1)) >> 9
    assert (up == (r > thr[None, :])).all() and (up == ((r / 17.0) > ((mm + 0.5) / 256.0))).all()
    assert all(((x * 241) >> 12) == x // 17 for x in range(256))
    print("rule: integer == float definition == (r > thr[m]) for all 65,536 (v, m) pairs; (v * 241) >> 12 == v / 17 for 0..255")
    sh = os.path.join(HERE, "build.sh")
    subprocess.run(["sh", sh], check=True)
    d = tempfile.mkdtemp(prefix="dcheck_", dir=os.environ.get("TMPDIR", "/private/tmp"))
    p = subprocess.Popen([os.path.join(HERE, "dcheck"), "dump", d])
    n = 0; bad = 0; kinds = {0: 0, 1: 0, 2: 0}; px_total = 0; rows_partial = 0; fails = []
    t0 = time.time()
    while True:
        rd = os.path.join(d, "c%d.ready" % n)
        while not os.path.exists(rd):
            if os.path.exists(os.path.join(d, "done")) or p.poll() is not None:
                if not os.path.exists(rd): break
            time.sleep(0.01)
        if not os.path.exists(rd): break
        meta = open(os.path.join(d, "c%d.meta" % n)).read().strip()
        kind = int(meta.split("kind=")[1].split()[0])
        cp = np.fromfile(os.path.join(d, "c%d.cproc" % n), dtype=np.uint8).reshape(H, W, 4)
        out = np.fromfile(os.path.join(d, "c%d.out" % n), dtype=np.uint8).reshape(H, W, 4)
        if kind == 2: exp = ref_dither(cp, mask); ok = bool((exp == out).all()); nd = int((exp != out).any(axis=2).sum())
        elif kind == 0: ok = bool((cp == out).all()); nd = int((cp != out).any(axis=2).sum())
        else:
            lv = (out[..., :3] % 17 == 0).all(); ok = bool(lv); nd = 0 if lv else -1
        kinds[kind] += 1; px_total += W * H
        if not ok: bad += 1; fails.append(meta + " differing px=%d" % nd)
        print(("OK   " if ok else "FAIL ") + meta + ("" if ok or nd < 0 else "  differing px=%d" % nd), flush=True)
        for ext in ("cproc", "out", "meta", "ready"): os.remove(os.path.join(d, "c%d.%s" % (n, ext)))
        open(os.path.join(d, "c%d.ack" % n), "w").close()
        n += 1
    rc = p.wait()
    shutil.rmtree(d, ignore_errors=True)
    print("\nSUMMARY: %d commits checked (kind 2 mask dither: %d, kind 0 untouched: %d, kind 1 FS level-set only: %d), %d px per commit compared exactly (kind 0 / 2), %d FAILED, dcheck rc=%d, %.0f s" % (
        n, kinds[2], kinds[0], kinds[1], W * H, bad, rc, time.time() - t0))
    if "--time" in sys.argv:
        subprocess.run([os.path.join(HERE, "dcheck"), "time", "5"])
    sys.exit(1 if (bad or rc or n == 0) else 0)

if __name__ == "__main__":
    main()
