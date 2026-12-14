"""Shared helpers for the GPU-dither study (host only). Run with /opt/homebrew/bin/python3.14 -I (add the dir to sys.path)."""
import ctypes
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
V2 = "~/Desktop/Bigme/work/design/color-baseline/v2"
for p in (V2, V2 + "/own/r2"):
    if p not in sys.path:
        sys.path.insert(0, p)
W, H = 2480, 1860
LEVELS = np.arange(16) * 17

# ---------------------------------------------------------------- the real FS
_lib = None


def _fs():
    global _lib
    if _lib is None:
        _lib = ctypes.CDLL(os.path.join(HERE, "build", "libfsref.dylib"))
        _lib.fs_run.argtypes = [ctypes.c_void_p] * 4 + [ctypes.c_int] * 6
    return _lib


def _rgba(rgb):
    a = np.empty(rgb.shape[:2] + (4,), np.uint8)
    a[..., :3] = rgb
    a[..., 3] = 255
    return np.ascontiguousarray(a)


class FS:
    """State of the shim's smoothing pass (g_csm, g_csm_in). full() = a flip / first pass; inc() = incremental pass of
    color_apply_inc (rows that differ from the last input are 'converted'; rows top..bot rerun from zero error; an unchanged
    input pixel keeps its last output)."""

    def __init__(self, opt=1):
        self.opt = opt
        self.out = None
        self.inp = None

    def full(self, rgb):
        cur = _rgba(rgb)
        self.out = np.zeros_like(cur)
        self.inp = np.zeros_like(cur)
        rc = np.ones(cur.shape[0], np.uint8)
        _fs().fs_run(cur.ctypes.data, self.out.ctypes.data, self.inp.ctypes.data, rc.ctypes.data, cur.shape[1], cur.shape[0], 0, 0, cur.shape[0], self.opt)
        return self.out[..., :3].copy()

    def inc(self, rgb):
        cur = _rgba(rgb)
        chg = np.any(cur != self.inp, axis=(1, 2))
        if not chg.any():
            return self.out[..., :3].copy()
        ys = np.nonzero(chg)[0]
        rc = chg.astype(np.uint8)
        _fs().fs_run(cur.ctypes.data, self.out.ctypes.data, self.inp.ctypes.data, rc.ctypes.data, cur.shape[1], cur.shape[0], 1, int(ys[0]), int(ys[-1]) + 1, self.opt)
        return self.out[..., :3].copy()


def q16(v):
    """nearest of the 16 panel levels, exactly the shim's ((v*240+2160)>>12)*17 for v in 0..255 (integer arrays)."""
    v = np.asarray(v, np.int32)
    return (((v * 240 + 2160) >> 12) * 17).astype(np.uint8)


# ---------------------------------------------------------------- images
def _paste_screen(fn):
    import make_testscreens as TS
    TS.W, TS.H = W, H
    return np.asarray(fn().convert("RGB"))


def gradients():
    x = np.linspace(0, 1, W)[None, :]
    g = np.zeros((H, W, 3))
    # top: gray ramp 0..255 across the width (rows 0..400), then a dark-range ramp 0..64 and a light range 192..255
    bands = [(0, 255), (0, 64), (96, 160), (192, 255)]
    y = 0
    for lo, hi in bands:
        v = lo + (hi - lo) * x
        g[y:y + 230] = v[..., None]
        y += 230
    # vertical gray ramp strip (left 700 px) below
    vy = np.linspace(0, 255, H - y)[:, None]
    g[y:, :700] = vy[..., None]
    # colour ramps: R, G, B, C, M, Y, skin-ish, pastel to white
    cols = [(255, 0, 0), (0, 255, 0), (0, 0, 255), (0, 200, 220), (230, 0, 200), (240, 220, 0), (226, 172, 138), (180, 210, 255)]
    h2 = (H - y) // len(cols)
    for i, c in enumerate(cols):
        t = x * np.ones((h2, 1))
        seg = (1 - t[..., None]) * np.array(c, float) * 0.15 + t[..., None] * np.array(c, float)   # dark -> full colour
        g[y + i * h2:y + (i + 1) * h2, 700:] = seg[:, 700:]
    return np.clip(np.rint(g), 0, 255).astype(np.uint8)


def dark_text():
    from PIL import Image
    t = np.asarray(Image.open(V2 + "/textenh/pages/text_cream.png").convert("RGB")).astype(float)
    return np.clip(np.rint(255 - t * 0.85 - 10 + np.array([0, 2, 8])), 0, 255).astype(np.uint8)   # inverted: light text on a dark ground


def load_images():
    from PIL import Image
    ld = lambda n: np.asarray(Image.open(V2 + "/textenh/pages/" + n).convert("RGB"))
    return {
        "grad": gradients(),
        "skin": _paste_screen(__import__("make_testscreens").skin),
        "ui_light": ld("text_cream.png"),
        "ui_dark": dark_text(),
        "dark_ui_mock": _paste_screen(__import__("make_testscreens").dark_ui),
        "comic": ld("comic.png"),
        "pastel": _paste_screen(__import__("make_testscreens").pastels),
        "photo": ld("image.png"),
    }


def convert(src, look="today"):
    """source sRGB -> what the shim's table lookup hands to the dither (stock-derived table through the harness; in memory only)."""
    import metrics as M
    import pipeline as P
    return P.apply_table(M.load_look(look), src)
