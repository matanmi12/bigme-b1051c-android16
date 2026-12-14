"""Scalar transcriptions of the shaders' integer math (python ints, line by line) against the vectorised host references.
This checks the FORMULAS and the wavefront schedule; it does not compile or run GLSL (glslangValidator only checks syntax).
python3.14 -I test_shader_ref.py"""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as C, cands as K
sys.path.insert(0, C.V2 + "/textenh")
import textenh_ref as TR

rng = np.random.default_rng(5)


def d1(v, m):                                     # dither_cfa_mask.frag dither1
    b = v // 17; r = v - 17 * b
    return 17 * (b + (1 if 512 * r > 17 * (2 * m + 1) else 0))


def test_mask():
    h, w = 60, 300
    img = rng.integers(0, 256, (h, w, 3)).astype(np.uint8)
    img[:5] = 255; img[5:10] = 0
    mk = K.mask_u8("bn255cfa_a4")
    ref = K.mask_quant(img, K.thresholds(mk, h, w))
    out = np.zeros_like(img)
    for y in range(h):
        for x in range(w):
            m = int(mk[y % 255, x % 255])           # texelFetch(uMask, (sp % 255))
            for c in range(3): out[y, x, c] = d1(int(img[y, x, c]), m)
    assert (out == ref).all(); print("mask shader formula == mask_quant: OK (%d px)" % (h * w))
    # all 256 values x all 256 thresholds against the float definition
    v = np.arange(256)[:, None]; m = np.arange(256)[None, :]
    b = v // 17; r = v - 17 * b
    up = 512 * r > 17 * (2 * m + 1)
    fl = (r / 17.0) > ((m + 0.5) / 256.0)
    assert (up == fl).all(); print("integer rule == float rule (r/17 > (m+.5)/256) for all 65536 pairs: OK")


def test_hybrid():
    from PIL import Image
    ui = np.asarray(Image.open(C.V2 + "/textenh/pages/text_cream.png").convert("RGB"))[300:360, 300:420]
    h, w = ui.shape[:2]
    mk = K.mask_u8("bn255cfa_a4")
    ref = K.hybrid_edge(ui, mk)
    def Y(p): return (54 * int(p[0]) + 183 * int(p[1]) + 19 * int(p[2]) + 128) >> 8
    out = np.zeros_like(ui)
    # NB the host reference clamps at the edge of THIS crop; the shader clamps at the full frame: same code, other bounds
    for y in range(h):
        for x in range(w):
            lo, hi = 255, 0
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    yy = Y(ui[min(max(y + dy, 0), h - 1), min(max(x + dx, 0), w - 1)]); lo = min(lo, yy); hi = max(hi, yy)
            rg = hi - lo; s = min(rg - 24 if rg > 24 else 0, 40)
            t2 = (int(mk[y % 255, x % 255]) * (40 - s) + 128 * s + 20) // 40
            for c in range(3): out[y, x, c] = d1(int(ui[y, x, c]), t2)
    assert (out == ref).all(); print("hybrid shader formula == hybrid_edge: OK")


def test_textenh():
    from PIL import Image
    ui = np.asarray(Image.open(C.V2 + "/textenh/pages/text_cream.png").convert("RGB"))[300:380, 300:420]
    h, w = ui.shape[:2]
    for S in (30, 100):
        ref = TR.edge_darken(ui, S)
        k = (S * 590) >> 8
        def prep(y, x):
            p = ui[min(max(y, 0), h - 1), min(max(x, 0), w - 1)]
            r, g, b = int(p[0]), int(p[1]), int(p[2])
            yy = (54 * r + 183 * g + 19 * b + 128) >> 8; ch = max(r, g, b) - min(r, g, b)
            return yy, min(max((56 - ch) * 2, 0), 64), ch <= 24
        out = ui.copy()
        for y in range(h):
            for x in range(w):
                y0, gate, _ = prep(y, x); l = h_ = y0
                for dy in (-1, 0, 1):
                    for dx in (-1, 0, 1):
                        yy, _, nt = prep(y + dy, x + dx)
                        if (dx or dy) and nt: l = min(l, yy); h_ = max(h_, yy)
                df = h_ - l - 20 if h_ - l > 20 else 0
                e = min((df * 100) >> 7, 64); wl = min(((230 - y0 if y0 < 230 else 0) * 13) >> 4, 64)
                a1 = (e * gate) >> 6; a2 = (a1 * wl) >> 6; m = (k * a2 + 32) >> 6
                d = (m * (y0 - ((3 * l) >> 2)) + 128) >> 8
                for c in range(3): out[y, x, c] = max(int(ui[y, x, c]) - d, 0)
        assert (out == ref).all(); print("textenh shader formula == textenh_ref.edge_darken (S=%d): OK" % S)


def test_wave():
    W, H, R = 64, 50, 16
    img = rng.integers(0, 256, (H, W, 3)).astype(np.uint8)
    ref = K.fs_tiled(img, 8, R)
    out = np.zeros_like(img)
    for s in range(8):
        x0, x1 = W * s // 8, W * (s + 1) // 8; w = x1 - x0
        for gy in range((H + R - 1) // R):
            ring = np.zeros((R, 4, 3), int); carry = np.zeros((R, 3), int)
            for t in range(w + 2 * (R - 1)):
                writes = []
                for r in range(R):                          # all invocations of a step read the ring first (barrier-separated steps)
                    y = gy * R + r; x = t - 2 * r
                    if y < H and 0 <= x < w:
                        acc = carry[r].copy()
                        if r > 0:
                            eA = ring[r - 1][(x - 1) & 3] if x > 0 else 0
                            eB = ring[r - 1][x & 3]
                            eC = ring[r - 1][(x + 1) & 3] if x + 1 < w else 0
                            acc = acc + eA + 5 * eB + 3 * eC
                        px = img[y, x0 + x].astype(int)
                        v = np.clip(px + (acc >> 4), 0, 255); q = ((v * 240 + 2160) >> 12) * 17; e = v - q
                        carry[r] = 7 * e; writes.append((r, x & 3, e)); out[y, x0 + x] = q
                for r, sl, e in writes: ring[r][sl] = e     # visible after the barrier
    assert (out == ref).all(); print("wavefront schedule == fs_tiled(8 strips, 16-row restart): OK")


if __name__ == "__main__":
    test_mask(); test_hybrid(); test_textenh(); test_wave()
