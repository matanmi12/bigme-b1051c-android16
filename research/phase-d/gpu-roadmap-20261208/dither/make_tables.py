"""out/quality.json + out/temporal.json -> out/results.md (the tables of REPORT.md)."""
import json, os
import numpy as np
O = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
q = json.load(open(O + "/quality.json")); t = json.load(open(O + "/temporal.json"))
Q, BN = q["quality"], q["bn"]
imgs = list(Q); cands = list(Q[imgs[0]])
NAMES = {"fs_strips8": "FS (shim, 8 strips) [own C == shim: bit-identical]"}
def mean(c, k, subset=None):
    v = [Q[i][c].get(k) for i in (subset or imgs)]; v = [x for x in v if x is not None]
    return float(np.mean(v)) if v else float("nan")
scroll_key = {"fs_strips8": "fs_real_incremental(reuse)"}
rect = t["rect"]["photo"]; rect_ui = t["rect"]["ui_light"]
L = ["## Table 1: all candidates, mean over the 8 images (host numbers)\n",
     "hvsL / hvsC: CSF-weighted RMS error of L* / of (a*,b*) against the undithered converted frame, through the per-channel CFA reconstruction (viewer model), 72 px/deg. "
     "rgbL: same luminance error WITHOUT the CFA model. flat dE: mean colour error of the sigma-8 px low-passed output over flat areas (tone accuracy; the FS bias is a mean about -0.3 level). "
     "edge rms: pixel-level L* RMS error in a 3 px band around text/line edges (ui_light, ui_dark, comic; nearest rounding = 0.91). "
     "BN lf / aniso: low-frequency share and angular anisotropy of the panel-mosaic spectrum on flat gray fields (blue noise: low lf, aniso near 0; Bayer/IGN: strong lines). "
     "scroll: share of pixels whose output changes in a 1 px scroll of 'photo' (content-only floor = nearest 0.228).\n",
     "| candidate | hvsL | hvsC | rgbL | flat dE | edge rms | BN lf | BN aniso | scroll 1px photo | rect: px changed outside (photo / ui_light) |\n|---|---|---|---|---|---|---|---|---|---|\n"]
def f(x, n=3): return "-" if x is None or (isinstance(x, float) and np.isnan(x)) else ("%.*f" % (n, x))
for c in cands:
    if c in ("hyb2_cfa_edge", "hyb3_cfa_edge", "fs_wave_r64", "dot8_vc_t32"): pass
    bn = BN.get(c, {})
    sc = t["scroll"]["photo_1px"].get(scroll_key.get(c, c))
    ro = "-"
    key = {"fs_strips8": "fs_real_stateless(no reuse rule)"}.get(c, c + " (stateless)")
    if key in rect:
        ro = "%d / %d" % (rect[key]["outside"], rect_ui[key]["outside"])
        if c == "fs_strips8": ro += " (stateless); real code with reuse rule: %d / %d" % (rect["fs_real_incremental(reuse)"]["outside"], rect_ui["fs_real_incremental(reuse)"]["outside"])
    elif c == "nearest": ro = "0 / 0"
    L.append("| %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |\n" % (NAMES.get(c, c), f(mean(c, "hvsL")), f(mean(c, "hvsC")), f(mean(c, "hvsL_rgb")), f(mean(c, "flat_dE")),
             f(mean(c, "edge_rms", ("ui_light", "ui_dark", "comic")), 2), f(bn.get("lf")), f(bn.get("aniso")), f(sc), ro))
L.append("\n## Table 2: hvsL (CFA model) per image\n\n| candidate | " + " | ".join(imgs) + " |\n|---|" + "---|" * len(imgs) + "\n")
for c in cands: L.append("| %s | %s |\n" % (NAMES.get(c, c), " | ".join(f(Q[i][c]["hvsL"]) for i in imgs)))
L.append("\n## Table 3: hvsC (CFA model) per image\n\n| candidate | " + " | ".join(imgs) + " |\n|---|" + "---|" * len(imgs) + "\n")
for c in cands: L.append("| %s | %s |\n" % (NAMES.get(c, c), " | ".join(f(Q[i][c]["hvsC"]) for i in imgs)))
L.append("\n## Table 4: scroll test, share of pixels (any channel) that change level between consecutive frames\n\n")
sk = list(t["scroll"]); cols = list(t["scroll"][sk[0]])
L.append("| content | " + " | ".join(cols) + " |\n|---|" + "---|" * len(cols) + "\n")
for k in sk: L.append("| %s | %s |\n" % (k, " | ".join("%.3f" % t["scroll"][k][c] for c in cols)))
L.append("\n## Table 5: 240x160 rectangle brightened by 24 levels; pixels outside it that change (inside = 38400 for all)\n\n| candidate | photo | ui_light |\n|---|---|---|\n")
for k in rect: L.append("| %s | %d | %d |\n" % (k, rect[k]["outside"], rect_ui[k]["outside"]))
open(O + "/results.md", "w").write("".join(L)); print("".join(L))
