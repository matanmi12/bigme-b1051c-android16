# Color pipeline 2.0: current state (2026-11-28)

Starting point for the pipeline-v2 work. Everything here was read from the local tree or read-only from the tablet on
2026-11-28. Nothing on the tablet was changed.

## 1. What is live on the tablet

| Item | Value |
|---|---|
| Build | InKognito beta 1 (TrebleDroid 16), `beta1-20261112: update done; 7 modules, 0 failed` |
| eink-compat module | 0.1.55 (vc 56); live `post-fs-data.sh` identical to `work/module/b1051c-eink-compat/post-fs-data.sh` |
| Live shim | md5 `1a2e272c…` = `work/shim/out/prod-0.1.55/hwcomposer.mtk_common.stripped.so` = the module copy |
| Newer local shim build | `work/shim/out/hwcomposer.mtk_common.stripped.so` (md5 `e89e7fd9…`, 28.11) is NOT installed |
| E-Ink Control | 0.15.25 (vc 75); einkui 0.4.10; sleep 0.2.6 |
| Global profile | Custom (4): vivid 50, contrast 50, color brightness 50, refresh 180 (Regal), `clean_every` 20 |
| Front light (saved) | cold 212, warm 0, `light_preset` 4 (Custom) |

Effective colour parameters (the look called `today` in this folder):

| Knob | Live value | Source |
|---|---|---|
| `vendor.xrz.global_color_enhance` / `_contrast` / `_brightness_level` / `_color_mode` | 50 / 50 / 50 / 4 | E-Ink Control |
| `ok_sat` | 60 | post-fs-data.sh |
| `ok_neutral`, `tone`, `lut`, `cal`, `level_white`, `fast_dither` | unset: code defaults 20, 0, -1, 0, 0, -1 | shim |
| `level_black` | 0 (20 in the KOReader and Kindle profiles) | E-Ink Control |
| `vivid_fast`, `smooth`, `gc16_prep`, `standby_dither`, `scroll_clean` | 1, 1, 1, 0, 2 | post-fs-data.sh |
| `color_threads` | 4 | E-Ink Control |

`/data/vendor/b1051c/color/` does not exist on the tablet, so there is no `cal.lut`. A physical test through the
existing `cal` knob needs the directory and a file pushed first.

The log buffer held no `colour tables:` line, so the on-device table build time was not read this time (the code
comment says about 130 ms; the 26.10 log recorded 83 ms for a cal table).

## 2. Where things are

| What | Path |
|---|---|
| Shim source (current) | `work/shim/hwcshim.cpp`; colour block lines 667-892, `struct ColorParams` at 256 |
| Stock LUT data | `work/shim/lut_data.h`, `work/shim/lut/g_c001.bmp`, `g_c002.bmp` |
| E-Ink Control source | `work/app/einkctl/src/org/b1051c/einkctl/{Eink,Profiles,MainActivity}.java` |
| Calibration scripts | `work/design/color-baseline/` (`build_lut.py`, `calib_capture.py`, `calib_analyze.py`, `eval_cal.py`, `closed_loop.py`, `make_card.py`) |
| Panel models | `research/phase-d/color-calib-2026-10-26/panel_model_color_cl2.npz` (Color light), `research/phase-d/color-calib-2026-10-22/panel_model_big.npz` (cold light) |
| Host tooling of this work | `work/design/color-baseline/v2/` (see its `README.md`) |
| Donor firmware | `work/donor/` (private; never staged for the public repo) |

The task brief named `shim/tools/make_lut_header.py` and `apps/einkctl/`. Neither exists in the private tree: the
generator of `lut_data.h` is not on disk, and the app lives under `work/app/einkctl/`.

## 3. Host tooling built on 2026-11-28

- `v2/host/`: a harness that compiles the colour block of `hwcshim.cpp` unmodified (extracted by its marker comments)
  and dumps the tables. `v2/golden/` holds 12 reference tables.
- `v2/pipeline.py`: numpy port of every stage. It matches all 12 golden tables byte for byte.
- `v2/panel.py`, `metrics.py`, `softproof.py`, `gamut_report.py`: panel simulator on the two measured models.
  Under the Color-light model it predicts the logged group hue errors of `today` within about 2 degrees. Under the
  cold model its lightness is offset by about 8 L* and is not to be trusted; chroma is usable.
- Host builds with and without FMA contraction differ in 7 of 262,144 entries of `today` (one by 11 LSB), so the
  device table can differ from the golden at a handful of points.

## 4. Contradictions between older documents and the code

| Document says | Actual |
|---|---|
| `post-fs-data.sh` comment: `ok_sat` 60 "on top of vivid 50" | The app's built-in Default preset has vivid 0. Vivid 50 comes from the ROM default profile (Custom 50/50/50) and from the owner's setting. |
| WAVE3-NIGHT section 3: HD 256 is "a light blur" | Superseded by HD256-SMOOTHING.md: 16-level Floyd-Steinberg in 8 strips. |
| KERNEL-DITHER: GC16 inherits the last dither | Corrected on 26.10: the GC16 takes the commit's own dither field. `gc16_prep 1` relies on that. |
| Memory note: calibration table deployed at `/data/vendor/b1051c/color/cal.lut` | Gone since the clean install of 11.11. |
| Calibration was done under the Color light preset (196/202) | The owner's saved light is cold 212 / warm 0, closer to the 22.10 cold-heavy model. |
| All panel models | Measured with `smooth 0`. The default is now `smooth 1` (rounding quantizer instead of the kernel's floor). |

## 5. Open questions carried into the experiments

1. Which front-light mix should the final table target? The two models differ strongly (max C* about 22 vs 37).
2. Is the stock LUT texture sampled nearest or linear on stock 4.9.0? Strings cannot tell. Bigme's newer B651
   firmware samples at cell centers, see DONOR-FIRMWARE-COMPARISON.md.
3. Where does B651 3.4.6 apply saturation, contrast and brightness? Its SurfaceFlinger shader no longer has them.
4. Does any candidate look better on the physical panel? Only photographs and the owner's eye can answer.
