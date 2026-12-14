"""Quality table: python3.14 -I evaluate.py [image ...]   -> out/quality.json, out/quality.md"""
import json, os, sys, time
import numpy as np
from multiprocessing import Pool
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as C, cands as K, metrics_d as MD

OUT = os.path.join(C.HERE, "out")
EDGE_IMGS = ("ui_light", "ui_dark", "comic")


def one(name):
    t0 = time.time()
    src = C.load_images()[name]
    ref = C.convert(src)
    ref_rec_lab = MD.srgb_to_lab(MD.cfa_recon(ref))
    ref_rgb_lab = MD.srgb_to_lab(ref)
    fm = MD.flat_mask(ref)
    band, _ = MD.edge_band(ref) if name in EDGE_IMGS else (None, None)
    res = {}
    for cn, fn in K.candidates().items():
        o = fn(ref)
        o_rec_lab = MD.srgb_to_lab(MD.cfa_recon(o))
        eL, eC = MD.hvs_error(ref_rec_lab, o_rec_lab)
        eL2, eC2 = MD.hvs_error(ref_rgb_lab, MD.srgb_to_lab(o))        # plain RGB model (no CFA)
        r = dict(hvsL=eL, hvsC=eC, hvsL_rgb=eL2, hvsC_rgb=eC2)
        r["flat_dE"], r["flat_dL"] = MD.flat_tone(ref_rec_lab, o_rec_lab, fm)
        if band is not None:
            r["edge_rms"], r["edge_slope"] = MD.edge_metrics(ref, o, ref_rec_lab, o_rec_lab, band)
        res[cn] = r
    print(name, "done %.0fs" % (time.time() - t0), flush=True)
    return name, res


def bn_patches():
    """blue-noise statistics on constant gray fields (crop 512x256 inside the 3rd FS strip)."""
    ref_levels = {"v62": 62, "v128": 128, "v200": 200}
    res = {}
    for cn, fn in K.candidates().items():
        if cn in ("nearest",): continue
        rr = {}
        for ln, v in ref_levels.items():
            im = np.full((C.H, C.W, 3), v, np.uint8)
            o = fn(im)
            idx = MD.cfa_index(C.H, C.W)
            mos = np.take_along_axis(o, idx[..., None], 2)[..., 0]          # the panel mosaic: one channel per pixel
            lv = mos[300:812, 640:896].astype(float)
            frac = (v - 17 * (v // 17)) / 17.0
            rr[ln] = MD.bn_stats(lv, frac)
        res[cn] = {k: [float(np.mean([rr[l][i] for l in rr])) for i in range(3)] for k in ("all",) for i in [0]} if False else \
            dict(lf=float(np.mean([rr[l][0] for l in rr])), aniso=float(np.mean([rr[l][1] for l in rr])), peak=float(np.mean([rr[l][2] for l in rr])))
    return res


if __name__ == "__main__":
    names = sys.argv[1:] or list(C.load_images().keys())
    os.makedirs(OUT, exist_ok=True)
    with Pool(4) as p:
        q = dict(p.map(one, names))
    bn = bn_patches()
    json.dump(dict(quality=q, bn=bn), open(os.path.join(OUT, "quality.json"), "w"), indent=1)
    print("written")
