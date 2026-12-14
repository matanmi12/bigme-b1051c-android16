"""Previews + blind kit. Inputs are the test screens through the 1D IDENTITY path (no stock colour table at all), so nothing
stock-derived ends up in the outputs. python3.14 -I previews.py"""
import json, os, random, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as C, cands as K, metrics_d as MD
import panel as PL

OUT = "~/Desktop/Bigme/work/design/color-baseline/v2/gpu-dither"
STRONG = ["fs_real", "bn255cfa_a4", "hyb_cfa_edge", "bn256_same", "bayer16", "fs_wave_r256", "dot16_vc_t32"]
CROPS = {   # name -> (image, x, y)  crop origin; 360x240 at 1:1, the top-left 120x80 again at 3x nearest neighbour
    "ui_light_text": ("ui_light", 300, 300), "ui_dark_text": ("ui_dark", 300, 300),
    "grad_gray_mid": ("grad", 1100, 40), "grad_gray_dark": ("grad", 300, 270), "grad_colour_ramp": ("grad", 1300, 1250),
    "skin": ("skin", 700, 500), "comic": ("comic", 900, 600), "pastel": ("pastel", 500, 400), "photo": ("photo", 1200, 700),
}
FONT = ImageFont.load_default(size=14)


def render_panel(rgb8_or_float, model):
    lab = model.forward(rgb8_or_float)
    return PL.lab_to_srgb8(lab)


def font_label(im, text):
    d = ImageDraw.Draw(im); d.rectangle([0, 0, im.width, 18], fill=(0, 0, 0)); d.text((3, 2), text, fill=(255, 255, 0), font=FONT)


def main():
    os.makedirs(OUT + "/crops", exist_ok=True); os.makedirs(OUT + "/kit/screens", exist_ok=True)
    model = PL.PanelModel.load("color_cl2")
    ims = C.load_images(); cd = K.candidates(); cd["fs_real"] = lambda im: C.FS().full(im)
    ident = {k: v for k, v in ims.items()}                       # identity colour path: the dither sees the source as is
    outs = {}
    need = sorted({v[0] for v in CROPS.values()} | {"ui_light", "ui_dark", "grad", "skin", "comic", "photo"})
    for n in need:
        outs[n] = {c: cd[c](ident[n]) for c in STRONG}
    idx = ["# Preview index (candidate, image, crop)\n", "Each PNG: columns = candidates in the order below; top row = 360x240 at 1:1 through the CFA reconstruction (viewer model: one channel per pixel, Gaussian 1.2 px) and the measured panel colour model; bottom row = the top-left 120x80 of the same area at 3x nearest neighbour, raw pixels (no CFA model) through the panel colour model. First column is always the shim's FS (reference).\n",
           "Input = source image through the identity colour path (no stock table). The panel model is a 9^3 colour grid: it does not model grain, ghosting or the real CFA; the real judgement is on the panel.\n",
           "| file | image | crop origin (x,y) | candidates (left to right) |\n|---|---|---|---|\n"]
    for cname, (im, x0, y0) in CROPS.items():
        x0 -= (x0 - y0) % 3                                  # keep the CFA phase of the crop equal to the full frame's: (y - x) mod 3 == 0 at the origin
        cols = []
        for c in STRONG:
            sub = outs[im][c][y0 - 8:y0 + 248, x0 - 8:x0 + 368]               # 8 px margin keeps (x - y) mod 3 and the filter support
            rec = MD.cfa_recon(sub)[8:248, 8:368]
            a = render_panel(np.clip(rec, 0, 255).astype(np.float32) / 255.0, model)
            z = outs[im][c][y0:y0 + 80, x0:x0 + 120]
            b = np.asarray(Image.fromarray(render_panel(z, model)).resize((360, 240), Image.NEAREST))
            col = np.vstack([a, b]); col = np.ascontiguousarray(col)
            pim = Image.fromarray(col); font_label(pim, c); cols.append(np.asarray(pim))
        sheet = np.hstack([np.pad(cl, ((0, 0), (0, 6), (0, 0)), constant_values=40) for cl in cols])
        fn = "crop_%s.png" % cname
        Image.fromarray(sheet).save(os.path.join(OUT, "crops", fn))
        idx.append("| crops/%s | %s | %d,%d | %s |\n" % (fn, im, x0, y0, ", ".join(STRONG)))
    open(os.path.join(OUT, "INDEX.md"), "w").write("".join(idx))
    # --------------------------------------------------------------- blind kit: full-screen 2480x1860 PNGs, levels 0,17..255 only
    kit_c = ["fs_real", "bn255cfa_a4", "hyb_cfa_edge", "bn256_same"]
    labels = ["A", "B", "C", "D"]; random.SystemRandom().shuffle(labels)
    key = dict(zip(labels, kit_c))
    man = {}
    for n in ("grad", "skin", "ui_light", "ui_dark", "comic", "photo"):
        for lab, c in key.items():
            fn = "screens/%s_%s.png" % (n, lab)
            Image.fromarray(outs[n][c]).save(os.path.join(OUT, "kit", fn), optimize=True)
            man[fn] = dict(size=os.path.getsize(os.path.join(OUT, "kit", fn)))
    json.dump(dict(key=key, note="open only after the test is finished"), open(os.path.join(OUT, "kit", "KEY_do_not_open_until_done.json"), "w"), indent=1)
    json.dump(man, open(os.path.join(OUT, "kit", "MANIFEST.json"), "w"), indent=1)
    print("labels hidden in KEY; wrote", len(man), "screens")


if __name__ == "__main__":
    main()
