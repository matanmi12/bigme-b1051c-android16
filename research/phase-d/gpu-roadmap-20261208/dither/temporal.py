"""Temporal tests: python3.14 -I temporal.py -> out/temporal.json
 rect : brighten a 240x160 rectangle of the input; count output pixels OUTSIDE it that change (any channel).
 scroll: content moves 1 px up per frame; share of pixels whose output changes between consecutive frames (any channel)."""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as C, cands as K

OUT = os.path.join(C.HERE, "out")
RX0, RX1, RY0, RY1 = 1000, 1240, 600, 760


def changed(a, b):
    return np.any(a != b, -1)


def main():
    ims = C.load_images()
    cd = K.candidates()
    res = {"rect": {}, "scroll": {}}
    for imn in ("photo", "ui_light"):
        base = C.convert(ims[imn]); mod = base.copy()
        mod[RY0:RY1, RX0:RX1] = np.clip(mod[RY0:RY1, RX0:RX1].astype(int) + 24, 0, 255).astype(np.uint8)
        inside = np.zeros(base.shape[:2], bool); inside[RY0:RY1, RX0:RX1] = True
        r = {}
        fs = C.FS(); o0 = fs.full(base); o1 = fs.inc(mod)
        ch = changed(o0, o1)
        r["fs_real_incremental(reuse)"] = dict(outside=int(ch[~inside].sum()), inside=int(ch[inside].sum()))
        a = C.FS().full(base); b = C.FS().full(mod); ch = changed(a, b)
        r["fs_real_stateless(no reuse rule)"] = dict(outside=int(ch[~inside].sum()), inside=int(ch[inside].sum()))
        for cn in ("bn255cfa_a4", "bn256_same", "bayer16", "dot16_vc_t32", "fs_wave_r256", "fs_tile64", "hyb_cfa_edge"):
            ch = changed(cd[cn](base), cd[cn](mod))
            r[cn + " (stateless)"] = dict(outside=int(ch[~inside].sum()), inside=int(ch[inside].sum()))
        res["rect"][imn] = r
    for imn, step in (("photo", 1), ("ui_light", 1), ("grad", 1), ("photo", 4)):
        f0 = C.convert(ims[imn]); f1 = np.roll(f0, -step, 0)
        r = {}
        fs = C.FS(); o0 = fs.full(f0); o1 = fs.inc(f1)
        r["fs_real_incremental(reuse)"] = float(changed(o0, o1).mean())
        r["fs_real_stateless"] = float(changed(C.FS().full(f0), C.FS().full(f1)).mean())
        for cn in ("nearest", "bayer16", "bn256_same", "bn255cfa_a4", "dot16_vc_t32", "fs_wave_r256", "hyb_cfa_edge"):
            r[cn] = float(changed(cd[cn](f0), cd[cn](f1)).mean())
        res["scroll"]["%s_%dpx" % (imn, step)] = r
        print(imn, step, {k: round(v, 3) for k, v in r.items()}, flush=True)
    json.dump(res, open(os.path.join(OUT, "temporal.json"), "w"), indent=1)
    print(json.dumps(res["rect"], indent=1))


if __name__ == "__main__":
    main()
