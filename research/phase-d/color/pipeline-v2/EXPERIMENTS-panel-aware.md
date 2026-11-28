# Panel-aware appearance looks: experiments (28.11.2026)

Host-side only (macOS, no device). Everything is MEASURED ON A MODEL (camera-derived 9^3 panel models) unless a line
says INTERPRETATION. Nothing here says a look "looks better" on the real panel; that needs photographs.
Code: `work/design/color-baseline/v2/{build_look.py,hue_warp.py,sweep_looks.py,tests/test_look_*.py}`; bulk output
`v2/out/looks/` (per candidate `cal.lut` + `params.json`; `sweep/results.json`, `sweep/candidates_eval_{color,cold}.csv`,
`sweep/selection.md|json`; `softproof/*.png`).

## 1. Algorithm (generalizes `build_lut.py`; all parameters are `build_look()` kwargs)
1. Forward sample F: 41^3 panel inputs -> Lab, gamut table G_p(h,L) (72x50, `build_lut.gamut_table`).
   `forward=panel` uses `panel.PanelModel` (real level spacing, the model metrics.py uses); `forward=legacy` is build_lut's own
   convention (uniform 0..1 trilinear on the 9^3 grid) and reproduces the rejected table exactly.
2. Hue warp s(h) (hue_warp.py): per-hue Cmax_p (1-2-1 circular smoothing once), DP over 72 bins of 5 deg maximizing
   `sum Cmax_p(h_i+s_i)/Cref - lam*sum (s_i/30)^2` s.t. `(h_{i+1}+s_{i+1})-(h_i+s_i) >= eps*5 deg`, |s|<=60, circular
   closure by trying every start shift, then 1-2-1 smoothing of s (linear, so the spacing bound survives).
   Target hue `h_t = h_s + alpha*s(h_s)`. Defaults lam .25, eps .4. Shift grid step is 1 deg, not 2.5: with 5-deg bins a
   2.5-deg step makes eps>=0.5 mean "no warp" and eps .25 identical to .4 (it still is, see 3).
3. Lightness. `gray`: `Lt = gray_p(L*src) + pull*(Lcusp_p(h_t) - gray_p(L*cusp_srgb(h_s)))` (additive, exactly build_lut).
   `today`: `Lt0` = L* that the `today` look gives on this model for that colour; `Lt = Lt0 + pull*(Lcusp_p(h_t) - Lt0)`.
   `pull = beta*rel`. Added dark guard (`dark0,dark1`): pull *= smoothstep((L*src-dark0)/(dark1-dark0)) (section 5).
4. Chroma `Ct = margin * G_p(Lt,h_t) * v(rel)`; `v = rel^gamma` or vibrance `1-(1-rel)^k`.
5. Inversion: nearest F point in (0.7 dL, dC, 3 dH about h_t), 1-2-1 smoothing, neutral blend smoothstep of source C* 3..15
   (`neutral0/neutral1`). Lattice points whose 3x3x3 neighbourhood is neutral are skipped (cannot influence the output);
   fork pool, float64. A build takes about 6 s.
6. Output 33^3 RGB8 `cal.lut` (107,811 bytes, index ((r*33+g)*33+b)*3) and the 64^3 look =
   `pipeline.build_table(Params(cal=1), cal=table33)`, i.e. the device's own trilinear evaluation at v/63.

Commands (all `/opt/homebrew/bin/python3.14 -I`, from `v2/`):
`hue_warp.py` (warp tables) | `build_look.py --repro` | `build_look.py --model color_cl2 --alpha 1 --tone-ref today --margin 1.2 --dark0 20 --dark1 45 --name X`
| `sweep_looks.py build` (~15 min, resumable) | `sweep_looks.py select` | `sweep_looks.py proof` | `tests/test_look_{warp,build}.py`.

## 2. Reproduction of the rejected table (MEASURED)
`calcolorcl2b-0.25.lut` vs `build_look(alpha 0, gray, beta 1, gamma .25, margin 1.1, forward legacy, color_cl2)`:
**0 of 107,811 bytes differ (max 0).** So the file was built by build_lut.py with `MODEL=panel_model_color_cl2.npz MARGIN=1.1`.
Checked variants: margin 1.0 gives mean |diff| 4.0 (max 35), margin 0.9 mean 10.8 (max 68), model color_cl1 mean 11.4 (max 134).
With `forward=panel` (real level spacing, the model the metrics use) the same parameters give 48,674 bytes different, mean
1.28, p99 15, max 66: not a bug; the nearest-point search on a 41^3 grid flips cells when the sample points move by <=0.4 code.
That is the inversion's own quantization noise (grid step 6.4 codes), and it is why alpha-0 sweep candidates differ a little
from cal_cl2b (e.g. cc15 C 7.7 / reds 8.5 same, volume 10176 vs 10192, CC |dh| 3.0 vs 2.7).
Other checks (tests): neutral lattice points exact; black/white fixed; 64-level gray axis is NOT exact (off-axis corner cells
of in-between grays are chromatic): within 4 codes for the rejected table, 3-7 codes for new ones. Same behaviour class.

## 3. Hue warp s(h), per 10 deg (MEASURED, lam .25, eps .4; Cmax = panel max C* at that hue)
| h | color s | Cmax before>after | cold s | Cmax before>after |
|---|---|---|---|---|
| 5 | +2 | 13.5>13.8 | -13 | 15.1>19.5 |
| 15 | -4 | 13.1>13.9 | -17 | 11.6>18.6 |
| 25 | -10 | 11.2>13.2 | -18 | 9.6>14.6 |
| 35 | -14 | 9.4>11.7 | -9 | 7.6>9.6 |
| 45 | -6 | 9.2>8.6 | -2 | 7.5>7.6 |
| 55 | -2 | 9.7>10.0 | -2 | 7.1>7.3 |
| 65 | -5 | 8.2>8.9 | -2 | 6.6>6.5 |
| 75 | +8 | 7.8>9.3 | +2 | 6.4>6.2 |
| 85 | +7 | 9.5>10.6 | +3 | 7.2>7.3 |
| 95 | +4 | 10.4>10.6 | -0 | 7.7>7.7 |
| 105 | -2 | 11.3>11.6 | -3 | 6.9>7.1 |
| 115 | -8 | 9.7>10.9 | -1 | 6.6>6.6 |
| 125 | -10 | 8.7>9.8 | +2 | 6.8>6.9 |
| 135 | -1 | 8.9>8.9 | +5 | 7.0>7.7 |
| 145 | +1 | 9.0>9.0 | +3 | 8.3>8.3 |
| 155 | -1 | 8.9>9.1 | +9 | 7.7>10.9 |
| 165 | -4 | 8.8>8.9 | +4 | 11.5>12.3 |
| 175 | -6 | 7.8>8.4 | +0 | 11.4>11.3 |
| 185 | -2 | 7.3>7.4 | +8 | 10.4>12.4 |
| 195 | +2 | 7.7>7.8 | +6 | 12.4>13.4 |
| 205 | -1 | 7.9>7.9 | +3 | 13.8>13.8 |
| 215 | +3 | 7.3>7.4 | +4 | 14.2>14.5 |
| 225 | +9 | 7.8>9.0 | +4 | 15.0>15.0 |
| 235 | +8 | 9.0>9.7 | +9 | 15.3>17.2 |
| 245 | +16 | 9.8>11.9 | +14 | 17.3>18.5 |
| 255 | +22 | 11.0>15.7 | +22 | 18.4>26.0 |
| 265 | +16 | 13.0>17.0 | +18 | 21.4>30.2 |
| 275 | +10 | 15.1>19.5 | +12 | 24.8>35.5 |
| 285 | +4 | 19.1>21.4 | +6 | 33.5>36.2 |
| 295 | -2 | 20.1>21.2 | -0 | 34.3>34.6 |
| 305 | -8 | 16.0>18.3 | -6 | 29.2>32.3 |
| 315 | -14 | 14.4>17.0 | -12 | 26.4>30.3 |
| 325 | -12 | 13.5>14.9 | -13 | 24.0>26.6 |
| 335 | -5 | 12.9>13.2 | -11 | 22.4>24.4 |
| 345 | -4 | 12.1>12.8 | -8 | 21.1>22.2 |
| 355 | +5 | 12.2>12.7 | -9 | 19.1>20.9 |

Reading: on both models the warp moves reds/oranges (h 15-45) toward ~10-25 (pinker; Color -13.5 at h 35, cold -18 at h 25) and
magentas (h 305-325) toward the violet peak by -7..-13, and violets/blues (h 245-275) up to +22 toward the magenta-blue
cusp (h ~290). Greens/cyans barely move (their Cmax is flat and low). Spacing is binding (min gap ratio 0.40 = eps) around the
steepest sections. Mean Cmax over hue 10.9 -> 12.0 (Color), 14.6 -> 16.7 (cold).
Lambda/eps (mean|s|, mean Cmax after): Color lam .1: 11.9 deg, 12.6; .25: 6.7, 12.0; .5: 3.8, 11.6; 1.0: 2.1, 11.3.
cold: lam .1: 15.5, 18.3; .25: 7.3, 16.7; .5: 4.0, 15.9; 1.0: 2.1, 15.4. eps .6 trims max|s| (22 -> 16 Color) and costs ~0.3 C*;
eps .25 == eps .4 (grid floor). Larger shifts than |s|~22 buy little.

## 4. Sweep (MEASURED ON MODEL; 71 candidates per light, each evaluated on both models)
Grid alpha {0,.5,1} x gamma {.25,.5} x beta {.5,1} x tone {gray,today} x margin {1,1.1} = 48, plus 7 variants (lam .1/.5, eps .6,
vibrance k 2/3, margin 1.2, alpha .75) and 16 dark-guard candidates (alpha {.5,1} x tone x margin {1.1,1.2} x guard {20-45,20-60}).
Metrics are metrics.py's (`compute`), plus 36-hue ring reversals, red-ramp health. Full columns in the CSVs (cold-view = other model).

### 4a. Findings before the dark guard (first 55 candidates)
- `tone=today, beta=1` lifts the dark-colour row from L* 64 (today) to 77: dark C* looks great (11.8 vs 9.9) but it is lightness
  bought by washing the darks out (and volume falls to ~8800). Same cusp pull exists in build_lut (cal_cl2b dark C* 4.8 at L 61
  because gray tone + inversion trade the other way). Hence the guard. `beta .5` halves it but also halves red chroma.
- red ramp: `today` has only 55 distinct outputs / longest flat run 10 (clipping); `tone=today` candidates inherit part of it
  (runs 4-8 in the recommended ones), gray-tone candidates are clean (64 distinct, run 1).
- "Reversals" in the 36-hue ring are not zero even with the pipeline off (4, worst 4.9 deg) or today (2, 4.5 deg), so the
  criterion used is worst backward step <= 2 deg (ties/noise); strict zero is met by cal_cl2b and some candidates only.

### 4b. Dominance of `today` (reds C*, skin C*, dark C*, gamut volume, S=1 min adjacent dE, all >= today)
**NONE on either light (71 candidates each).** Closest on Color (shortfall vs today):
| candidate | reds | skin | dark C* | volume |
|---|---|---|---|---|
| a1 today m1.2 dk20-45 (A) | 11.0 (=) | 7.2 (-15%) | 9.4 (-5%) | 9681 (-12%) |
| a1 today m1.2 dk20-60 (G) | 10.9 (-1%) | 7.1 (-17%) | 8.2 (-17%) | 9755 (-11%) |
| a1 today m1.1 eps .6 (no guard) | 10.7 (-3%) | 7.4 (-13%) | 11.4 (+) | 8929 (-19%) |
Separation is always won (2.0-2.6 vs 0.3). The unresolved gaps are skin C* (today reaches 8.5 by sliding skin hue 25 deg pinker;
the warp only reaches ~7.2 at 10 deg error) and gamut volume (hull of the 17^3 cube: today 10973, off 11855, cal 10192,
candidates 9500-10200; the hull shrinks because inversion margins pull the extreme colours inside, e.g. the blue corner goes
L 55 -> 71 at C 17). Cold: closest still misses reds and skin by >40% (it is a model built for the other geometry, see 6).
Pareto front (7 objectives incl. ColorChecker |dh| and gray tint): 57 of 71 on Color, so the front itself says little;
selection below uses explicit constraints, no composite score.

### 4c. Recommended (built and picked on Color; eligibility: ring worst reversal <= 2 deg, red-ramp run <= today's, ramp C*
drop <= 3, gray tint <= 1.5, dark row <= today + 7 L*)
Name key `aX_gY_bZ_tone_mM_dkA-B`. Numbers on the Color model (cold in 6).
| | today | cal_cl2b | off | A | B | C | D | F | G |
|---|---|---|---|---|---|---|---|---|---|
| params | | | | a1 today m1.2 dk20-45 | a1 gray m1.2 dk20-60 | a1 today m1.1 dk20-45 | a1 gray m1.2 dk20-45 | a.5 today m1.1 dk20-60 | a1 today m1.2 dk20-60 |
| reds C*/h/L* | 11.0/15/78 | 8.5/43/81 | 9.9/22/79 | 11.0/30/79 | 11.0/30/78 | 10.8/31/78 | 10.5/28/78 | 10.1/37/80 | 10.9/30/78 |
| cc15 C*/h | 11.3/8 | 7.7/26 | 6.3/358 | 12.7/14 | 12.7/14 | 12.6/15 | 10.6/9 | 11.4/21 | 12.7/14 |
| skin C*/L*/dh | 8.5/79/25 | 4.9/81/11* | 3.8/81/55* | 7.2/79/10 | 5.8/81/10* | 6.9/79/10 | 5.7/80/10* | 6.5/79/9 | 7.1/79/11 |
| dark C*/L* | 9.9/64 | 4.8/61 | 8.3/60 | 9.4/71 | 8.7/67 | 9.0/71 | 8.1/65 | 7.8/68 | 8.2/68 |
| dark min adj dE | 2.7 | 0.9 | 3.5 | 3.3 | 1.9 | 2.9 | 2.8 | 1.9 | 3.7 |
| S=1 / S=.5 C* | 10.2/8.0 | 11.1/9.3 | 9.8/3.2 | 12.5/12.1 | 12.5/11.0 | 12.2/11.9 | 12.6/11.0 | 11.5/11.2 | 12.4/12.1 |
| S=1 min adj dE | 0.3 | 2.5 | 7.5 | 2.6 | 2.5 | 2.0 | 2.5 | 2.0 | 2.6 |
| pastel C* | 7.6 | 6.7 | 1.8 | 11.4 | 7.8 | 11.1 | 7.8 | 10.6 | 11.4 |
| volume | 10973 | 10192 | 11855 | 9681 | 9895 | 9583 | 10178 | 9461 | 9755 |
| CC |dh| | 19.3 | 2.7 | 38.4 | 7.4 | 7.7 | 7.1 | 8.6 | 4.2 | 7.7 |
| gray tint max | 1.2 | 0.8 | 0 | 0.8 | 0.7 | 0.8 | 0.7 | 0.9 | 0.8 |
| red ramp distinct/run | 55/10 | 64/1 | 64/1 | 54/4 | 64/1 | 52/8 | 64/1 | 61/3 | 53/6 |
| ring reversals (worst deg) | 2 (4.5) | 0 (.6) | 4 (4.9) | 1 (1.1) | 0 | 0 (.2) | 1 (1.1) | 0 | 0 |
(* skin hue error meaningless, C* < 6.)
Rules: A = smallest worst shortfall vs today on reds/skin/dark/volume with S=1 adj >= 1.5; B = max reds C* (adj >= 1.5);
C = min ColorChecker |dh| keeping >= 95% of today's reds and >= 80% of its skin; D = max volume (adj >= 1.5, reds >= 90%);
F = most accurate with reds >= cal+1; G = max skin C* (adj >= 1.5).
Characterization (INTERPRETATION of the numbers): A "today's red chroma, hue 15 deg closer, greens/violets separated";
G same with a bit more skin and less dark; C the same at half today's hue error but flatter red ramp; B gray-tone twin:
clean ramps and darker darks, skin only 5.8; D largest hull of the set (10178, still -7%); F the most accurate (CC 4.2) that
still beats cal on reds (+1.6) and skin (+1.6) while keeping 2.0 separation.

## 5. Rejected / modified variants and why
- Unguarded `tone=today, beta=1` (lifts darks to L 77, volume 8700-8900): replaced by the dark guard (section 4a).
- vibrance k 2/3 vs gamma .25: reds equal, skin 6.8-7.6, no consistent gain; gamma .5 loses 0.5-1 skin C* everywhere.
- lam .1 (reds C* 11.6 but hue error 11 and ring reversal 1.7 deg; adj 2.5); lam .5 (reds 9.6): both off the front of interest.
- `alpha .5 today m1.2` candidates: 7.6 deg ring reversal, rejected by the guard. alpha .75 loses separation (1.3).
- beta .5: darks and volume better, reds/skin lose 1 C*; margin 1.2 (variant) raised reds/skin/dark C* a little vs 1.1 in the paired comparisons
  I looked at (A vs C), at no visible separation cost; margin >1 is allowed since the table is a coarse max.

## 6. Robustness across lights (MEASURED; Color-built table viewed under the cold model)
Cold: today reds 17.1 (h 354), skin 10.6, S=1 adj 0.5, volume 27172. Recommended under cold: reds 12.3-14.3 (**below today in
all six**: their target hue ~30 sits away from the cold panel's red peak at ~350), skin 6.2-8.2 (A 8.2, G 8.2, below today),
dark 14.0-14.7 (below 17.7), S=1 adj 3.0-3.7 (holds, 6x today), volume 23.7-25.7k (below 27.2k), CC |dh| 24.6-28.7 (better than
today 33.0), tint 1.0 (today 2.7). Ring reversals under cold: A 2 (2 deg), C 2, D 2, F 3 (3 deg), B 0, G 1 (1 deg).
Verdict: separation and hue accuracy transfer; **red/skin/dark chroma advantage over today does not** (a table tuned to
the Color light loses ~20% reds C* under the cold light; F worst). No candidate "falls apart" (no collapse, no big reversals)
but a Color-light table should not be the cold-light default. Cold-built twins (same parameters, cold model; checked on the first recommended set, see selection.md) viewed on Color:
reds ~7.6, skin ~4.7, adj 0.4-1.5: they are worse than today on Color. A table per light preset is the consistent conclusion.
Cold L* is unreliable (volume 27k vs 11k), so cold L-based comparisons (dark L, volume) are weak evidence.

## 7. Soft-proofs (Color model, absolute; `out/looks/softproof/{cc,patches,synthetic}_color_cl2_absolute_{1,2,3}.png`)
Sheets: 1 = today | cal_cl2b | A; 2 = today | B | C | D; 3 = today | F | G (`synthetic_source.png` = black-hue-white ramps,
skin gradient, S/V fields). I opened patches 1 and 2 and synthetic 1 (INTERPRETATION of what they show):
- Hue patches: today's three greens (HSV 90-150) are one gray-green and its blues/violets pale; A/B/C/D show greens
  separated (yellow-green, sage, teal), blue-violet row visibly richer (more saturated lilac/indigo), red/pink more saturated
  and slightly pinker/rose than the true hue; row S=.5 clearly more colorful than today.
- Skin: today is pink-rose, saturated; A/C/G are warmer and beige-leaning but less saturated than today; B/D are grayer
  (C* 5.7-5.8) and would read as dull skin, the main visible loss.
- Synthetic: today's skin gradient shows vertical stripes (posterization from its clipping); A's skin gradient is smoother.
  A shows darker-end banding in the blue/violet and red ramps (purple-gray steps below mid-ramp), similar in kind to
  cal_cl2b's; no tinted grays visible; the S/V fields are smooth. No blotchy-photo test was possible (no natural photo
  rendered). The soft-proof uses a camera model and understates what the owner sees.

## 8. Limits
Camera-derived 9^3 models validated to ~2 deg / ~1 C* on group metrics for Color only; the cold model's L* is offset. The panel
gamut is read from a coarse max-per-bin table; inversion noise ~ a few codes. Metrics are CIE76 on card groups (12 hues, 8 skins,
12 darks), not images. Gray axis of the 64 look deviates up to 3-7 codes between lattice points. Dominance test uses the five
named metrics only; skin C* alone is fully decided by the hue the table chooses to slide to, which is taste, not measurement.
Nothing was written to any device; the `cal.lut` files are loadable by the `cal` knob but are untested on hardware. A candidate
claim of "better" requires photographs on the tablet: suggested first test A (closest to today) and F (most accurate).
