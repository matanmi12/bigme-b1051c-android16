# Pipeline quality audit (host-side, numerical)

Date 2026-11-28. Question: does OUR OWN colour pipeline (hwcshim.cpp `process_px` baked into a 64^3 nearest table, then FS16 in the
16-level modes) lose quality through numerical artifacts? Everything here is computed on the Mac with the byte-exact numpy port
(`work/design/color-baseline/v2/pipeline.py`, checked equal to golden `today.npy` before every run). **All numbers are numerical.
Whether any of it is visible on the physical panel is UNVERIFIED.** No claims are made about what looks better.

Code and bulk data: `work/design/color-baseline/v2/audit/` (`variants.py` = all experimental stage variants, `common.py`, `audit_a.py`
... `audit_d.py`, `audit_card.py`, `lut_analysis.py`, `fs16.c`/`libfs16.dylib`; data in `audit/results/`). Run from that directory with
`/opt/homebrew/bin/python3.14 -I <script>`; `audit_c.py` needs `cc -O2 -dynamiclib -o libfs16.dylib fs16.c` first (done). matplotlib is not
installed; plots are Pillow PNGs, data is JSON/CSV.

Conventions. Params: `today` = sat50 con50 bri50 mode4 oks60 okn20 lut-1; `appdefault` = oks60 only (no 3D LUT: sat 0); `vivid70` = sat70
mode1; `comic` = sat90 con90 mode2. dE = OKLab Euclidean x100. C = OKLCh chroma (shown x100 where noted). Hue sectors by OKLCh hue of
the INPUT colour: red 358-45, orange 45-90, yellow 90-125, green 125-168, cyan 168-230, blue 230-295, magenta 295-358; sector tables only
use points with input C > 0.02. "Lattice" = the 64^3 grid (262,144 points, uniform in sRGB: it over-weights saturated colours; B4 has an
image-weighted check on the card). "Continuous" = `P.process` evaluated at every 8-bit input (this is what the stock shader computes).

---------------------------------------------------------------------------------------------------------------------------------

## A. Gray-axis neutrality and `lut_map`

### A1. Gray ramp, 256 inputs  (`audit_a.py` -> `results/A_results.json`, `A1_gray_*.csv`)

| params | path | max abs(B-R) | mean abs(B-R) | max abs(G-R) | tint chroma max (dE units) | tint hue |
|---|---|---|---|---|---|---|
| today | table nearest | **13** | 4.57 | 0 | 1.88 | 286 deg (blue-violet) |
| today | continuous (float) | 13.57 | 4.78 | 0 | 2.04 | 286 deg |
| appdefault | table / continuous | 0 / 0 | 0 | 0 | 0 | (no LUT in this config) |
| vivid70 | table | **0** | 0 | 0 | 0 | |
| vivid70 | continuous | **11.86** | 3.97 | 0 | 2.45 | 286 deg |
| comic | table | **0** | 0 | 0 | 0 | |
| comic | continuous | **94.1** | 18.7 | 4.5 | 14.75 | 281 deg |

`today` table worst per 32-wide input bin (max abs(B-R)): 6, 6, 11, 10, **13**, 12, 8, 4 (bins 0-31 ... 224-255). Worst input 156 (out
156,156,169); bins 64-191 reach 10-13. G == R everywhere (truncation hits R and G identically).

MEASURED: `today` grays carry a blue-violet tint up to 13 LSB (mean 4.6). In vivid70 and comic the TABLE is exactly neutral but the
continuous (stock-like) evaluation is not (12 and 94 LSB): there the nearest-lattice lookup happens to hide the effect because gray
reaches the LUT at exact integer coordinates.
INTERPRETATION: the tint only exists where the stages before the LUT move gray to non-integer LUT coordinates (the per-channel
contrast/brightness curves in `today`).

### A2. Stage trace and mechanism (64 lattice grays)

Max channel spread (LSB, float) per stage for `today`: input 0, contrast 0, brightness 0, vivid 0, OKLCh 0, **LUT 12.6**. First
non-neutral stage = `lut_map`. The LUT data itself is neutral: g_c001 and g_c002 neutral axis `cube[k,k,k]` has spread 0 at all 64 points.

Mechanism (gray lattice index -> LUT input value g (R=G=B to 1e-7) -> coordinates):

| gray idx | g | 63*g (R/G coord) | cell (int) | blue bf/bc, frac | cu[cell,cell,bf] | cu[cell,cell,bc] | result R,G,B | cu[39..] diag at cell |
|---|---|---|---|---|---|---|---|---|
| 39 | 0.618586 | 38.9709 | 38 | 38/39, 0.9709 | 157,157,157 | **156,156,169** | 156.03, 156.03, **168.65** | 157 (cell 38), 163 (cell 39) |
| 21 | 0.428034 | 26.9661 | 26 | 26/27, 0.9661 | 82,82,82 | 81,81,92 | 81.03, 81.03, 91.66 | 82 / 87 |
| 28 | 0.504367 | 31.7751 | 31 | 31/32, 0.7751 | 111,111,111 | 110,110,123 | 110.22, 110.22, 120.30 | 111 / 117 |

So R,G truncate to cell 38 while the blue weight 0.97 almost fully selects the tile above, i.e. the sample is the OFF-DIAGONAL entry
(38,38,39) instead of the diagonal (38,38,38) or (39,39,39). g_c001 has a local chroma gain of ~2.1 for low-chroma inputs
(`lut/g_c001.json`, input chroma < 0.05: gain 2.08), so a one-cell axis mismatch becomes ~+12 on B. Prediction check: variant (d) below
(truncate all three axes, no blue interpolation) gives exact neutrality (0 tint).
MEASURED: lead confirmed (R==G, B up to 13 higher, truncation of R/G vs interpolated blue). REFINEMENT: the size comes from the LUT's
off-axis gain (about 2x) times a up-to-1-cell axis mismatch; the LUT neutral axis is exact.

### A3. Is the tint in the stock design?

`research/phase-d/stock-bigme-display-stack.md` gives only prose ("3D-LUT from /system/etc/g_c001 (colorMode!=2) or g_c002") and no
lutMap formula. The verbatim shader (SF string @0x632b8) is in `research/phase-d/color/pipeline-v2/donor-raw/stock-shaders.txt`
lines 415-440:
```
float blueColor = b * 63.0;
texPos1.x = (quad1.x * 64.0) + (63.0 * r);   texPos1.y = (quad1.y * 64.0) + (63.0 * g);
float4 newColor1 = ColorTable.eval(texPos1);  float4 newColor2 = ColorTable.eval(texPos2);
float4 newColor = mix(newColor1, newColor2, fract(blueColor));
```
Our `lut_map` has the same coordinate math: no +0.5 offset, 63*r / 63*g unmodified, blue mixed with `fract(blueColor)`. The only open
point is what `ColorTable.eval(float2)` does with a fractional coordinate: truncation to texel floor(coord) is what a NEAREST-sampled
Skia image shader does (general Skia knowledge, not in any project document); the sampling mode is set outside the shader string and is
not recoverable from it. The code comment in hwcshim.cpp ("Skia image-shader eval, no filtering") states it without a source.
MEASURED: formula identical. NOT CONCLUSIVE: nearest vs linear filtering in stock. If stock is nearest (the shim's assumption) the
continuous column of A1 IS the stock behaviour (13.6 LSB `today`-like, 11.9 vivid70, 94 comic) and the tint is in the stock design.

### A4. `lut_map` variants (implemented in `variants.py`; whole-lattice difference vs current `today` table)

(a) round R/G to nearest cell, blue as stock; (b) full trilinear over the 64^3 cube; (c) tetrahedral; (d) diagnostic only: truncate
all 3 axes (no interpolation); (e) stock truncation with R/G coordinate + 1e-4 cell (see A5).

| variant | gray max abs(B-R) | gray tint chroma | diff8 mean / p95 / max (LSB, all channels) | dE mean / p95 / max |
|---|---|---|---|---|
| current (truncate) | 13 | 1.88 | 0 / 0 / 0 | 0 / 0 / 0 |
| (a) round R/G | 5 | 0.80 | 0.99 / 6 / 38 | 0.49 / 1.96 / 6.95 |
| (b) trilinear | 1 (G-R 1) | 0.15 | 0.87 / 4 / 30 | 0.45 / 1.47 / 6.00 |
| (c) tetrahedral | **0** | 0.00 | 0.87 / 4 / 30 | 0.45 / 1.47 / 6.00 |
| (d) trunc all axes (diag.) | 0 | 0.00 | 0.49 / 3 / 24 | 0.19 / 0.84 / 4.66 |
| (e) trunc + eps | 13 | 1.88 | 0.10 / 1 / 11 | 0.05 / 0.41 / 3.80 |

Mean chroma change vs current by hue sector (percent of sector chroma; negative = less), `today`:

| variant | red | orange | yellow | green | cyan | blue | magenta | max abs hue change |
|---|---|---|---|---|---|---|---|---|
| (a) round | +0.2 | +0.3 | +0.6 | +0.4 | +0.3 | -0.7 | 0.0 | 1.5 deg (cyan) |
| (b)/(c) interp | +0.2 | +0.2 | +0.6 | +0.4 | +0.2 | -0.7 | 0.0 | 1.5 deg (cyan) |
| (e) eps | +0.18 | +0.15 | +0.13 | +0.09 | 0 | 0 | 0 | ~0 |

vivid70: the same variants change the table by mean dE 0.6 (p95 2.0, max 8.3-10) and sector chroma by <= +1.0%; comic: identical to
current for all variants (every lattice sample is on integer coordinates).
MEASURED: removing the tint with (b)/(c) moves the look by mean dE 0.45 / p95 1.5 / max 6.0 and sector chroma by <= 0.7%, hue <= 1.5 deg.
The change is spread over the whole lattice (noise-like, +-1-4 LSB), not concentrated at the gray axis.

### A5. Numerical fragility (today)  (`audit_a.py`, `results/A5_fma_diff_entries.csv`)

* The LUT input never contains an exact 1.0 in R/G: `srgb_enc` of a clamped 1.0 gives **0.99999994** (float32), so 50,347 lattice
  points (19.2%) have R coordinate 62.999996 and 35,307 (13.5%) have G coordinate 62.999996 (`oklch_output_exact_1` = 0 channels;
  0.99999994 = 18.4% of all OKLCh output channels). Truncation puts them in cell 62 instead of 63 when the float32 sum
  `tile*64 + 62.999996` does not round up (tile 0 always; higher tiles by float32 rounding). After the sum rounding 24,937 (R) and
  21,955 (G) lattice points still sit 0 < dist < 1e-3 BELOW an integer; moving them to the integer cell changes the output by mean
  1.8 / p95 3 / max 15 LSB (R axis) and 1.5 / 4 / 14 (G axis). Points slightly ABOVE an integer: 136 / 132, jump mean 5, max 25.
  Exactly-integer coordinates: 25,528 / 13,515 usable points (jump up to 10 if a 1-ulp error pushed them down).
* FMA vs non-FMA golden `today`: **7 of 262,144 entries** differ (8 bytes): six by 1 LSB, one by 11 LSB. Five of the six 1-LSB cases
  are `lrintf` ties (e.g. 143.49994 vs 143.50012). The 11-LSB entry is lattice (6,22,17): LUT input G coordinate sum 228.99998474
  (1.5e-5 below 229), no-FMA (0,134,95) vs FMA (0,145,89), a real cell flip. Per-entry list: `results/A5_fma_diff_entries.csv`.
* Blue is not fragile: a floor/ceil flip near an integer is continuous (the mix weight goes to 0 or 1).

MEASURED: the truncation is fragile in principle (jump up to 25 LSB, 9% of lattice points sit just below an integer cell), but ulp-level
differences actually flipped only 1 entry in 262,144 (11 LSB). The systematic effect is the 0.99999994 artifact (A5 first bullet).
INTERPRETATION: the FMA lead is real but negligible; the 0.99999994 -> cell 62 behaviour is the larger, systematic one (still small:
variant (e) fixes it at mean 0.10 LSB).

---------------------------------------------------------------------------------------------------------------------------------

## B. Clipping

### B1. Where clamps trigger (64^3 lattice)  (`audit_b.py` -> `results/B_results.json`)

| params | contrast/brightness | HSL vivid `clampf01` | OKLCh out-of-gamut (linear RGB outside [0,1], tol 1e-6) | LUT |
|---|---|---|---|---|
| today | cannot | 0.0% of points | **86.6%** (neg channel 78.8%, >1 channel 52.4%, both 44.6%); excess mean 0.277, p95 0.79, max 1.19 linear | none possible (coord 0..62.999996, blue ceil <= 63) |
| appdefault | cannot | n/a | **78.1%** (neg 70.5%, >1 31.4%); excess mean 0.171, p95 0.54, max 1.19 | n/a |
| vivid70 | cannot | 0.0% | n/a | none |
| comic | skipped (mode 2) | skipped | n/a | none |

Final `today` table: 52.7% of output channel values are exactly 0 or 255 (appdefault 39.1%, vivid70 50.8%, comic 51.4%).
Image-weighted (card, every 2nd pixel, `audit_card.py`): 33.7% of all pixels, **66.1% of chromatic pixels** (C > 0.02), are
out of gamut in the OKLCh stage (sector clip share: red 73%, orange 85%, yellow 94%, green 80%, cyan 96%, blue 39%, magenta 46%).
MEASURED: the HSL vivid clamp never triggers (its output stays in gamut for these params); the OKLCh stage clamps most colours.

### B2. Effect of the per-channel clamp (affected points = all 227,007 in `today`)

Hue shift (deg, OKLCh of requested vs achieved), lightness shift (x100), chroma achieved / requested, `today`:

| gamut method | hue shift mean / p95 / max | abs dL x100 mean / p95 / max | signed dL x100 | chroma achieved/requested mean (min) |
|---|---|---|---|---|
| clamp (current) | **4.86 / 11.9 / 19.9** | 2.65 / 7.28 / 11.6 | +0.57 | 0.763 (0.598) |
| chroma clip (keep L, h) | 0.00 / 0.00 / 0.005 | 0.00 / 0.00 / 0.003 | 0.0 | 0.672 (0.625) |
| adaptive L0 (alpha 0.05) | 0.00 / 0.00 / 0.02 | 0.46 / 1.53 / 2.66 | -0.44 | 0.679 (0.532) |

Per input sector, clamp (mean hue shift deg / chroma ratio / signed dL x100): red 5.1 / 0.77 / -0.1; **orange 11.0** (max 19.9) / 0.79 /
-1.7; yellow 3.0 / 0.71 / +0.2; green 4.1 / 0.77 / +0.5; cyan 4.6 / 0.73 / +1.7; blue 4.9 / 0.77 / -0.4; magenta 4.3 / 0.76 / +2.4.
appdefault: hue shift 4.3 / 11.3 / 19.9, chroma ratio 0.80. Both alternatives keep hue to within 0.1 deg in every sector.
MEASURED: the clamp rotates hue by about 5 deg on average (11 deg orange) and ACHIEVES MORE chroma than a hue-preserving clip
(0.76 vs 0.67 of requested) because the shift rides along the gamut boundary. INTERPRETATION: the clamp trades hue accuracy for chroma;
the alternatives do the opposite.

### B3. Ramp health, `today` through the nearest table  (`results/B3_ramps.csv`, all params / primaries / 64+256 steps)

Format distinct outputs / longest run of identical consecutive outputs (steps) @ position (step index range). 256-step ramp
black->R->white: first 128 steps toward the primary, then toward white; "gray->P" = gray(128) to primary. Max distinct for gray->P is
64 (input cells) and ~127 for the 256-step black->P->white.

| ramp | R clamp | R chroma clip | R adaptive L0 |
|---|---|---|---|
| k->R->w, 64 steps | 55 / 10 @29-38 | 64 / 1 | 64 / 1 |
| k->R->w, 256 steps | 100 / **43 @113-155** | 114 / 4 @22-25 | 113 / 4 @26-29 |
| gray->R, 64 steps | 21 / 37 @27-63 | 36 / 7 @47-53 | 36 / 10 @52-61 |
| gray->R, 256 steps | 27 / **149 @107-255** | 44 / 9 @81-89 | 44 / 9 @81-89 |

Other primaries, 256-step k->P->w, distinct/longest run clamp -> chroma clip: G 80/63 -> 99/32; B 105/8 -> 114/4; C 83/73 -> 98/46;
M 91/75 -> 107/20; Y 87/71 -> 108/12; orange 154/4 -> 155/4. gray->P 256: G 30/117 -> 32/81; B 27/65 -> 45/9; C 33/102 -> 40/24;
M 29/134 -> 33/81; Y 35/94 -> 39/41. Other param sets: appdefault k->R->w 256: 95/67 -> 127/3 (chroma clip).
MEASURED: with the current clamp the red gray->R ramp ends in a single output colour for the last 149 of 256 steps (58% of the ramp)
and the black->R->white ramp has a flat 43-step zone around pure red; hue-preserving clipping brings these to 9 and 4 steps.
Part of the 4-9 step floor is the 64-cell lattice itself.

### B4. Does the OKLCh clamp matter in the FINAL output (after the stock LUT)?

Lattice, `today`, full pipeline clamp vs variant (diff8 = all channels, LSB):

| variant | diff8 mean / p95 / max | dE mean / p95 / max | points with any channel diff >= 3 | final chroma change, by input sector (%) R/O/Y/G/C/B/M | mean abs final hue change (deg) R/O/Y/G/C/B/M |
|---|---|---|---|---|---|
| chroma clip | 10.0 / 48 / 145 | **3.19 / 9.7 / 25.4** | 78% | -3.1 / -12.7 / -3.0 / -5.5 / 0.0 / -3.8 / -4.2 | 2.7 / 10.1 / 4.6 / 3.0 / 5.5 / 2.6 / 2.6 |
| adaptive L0 | 9.3 / 44 / 138 | 3.06 / 9.3 / 24.3 | 78% | -2.9 / -11.9 / -2.9 / -5.3 / 0.0 / -3.2 / -4.2 | 2.6 / 8.9 / 3.9 / 2.9 / 6.1 / 2.6 / 2.7 |

Final-output dL x100 vs clamp (chroma clip): red -0.2, orange +2.9, yellow +0.8, green -0.3, cyan -1.1, blue -0.3, magenta -1.8.
Image-weighted (card, chromatic pixels): clamp vs chroma clip dE mean 2.67 / p95 8.96 / max 22.2 (all pixels 1.36 / 6.9 / 22.2); per
sector final chroma ratio (chroma clip / clamp) red 0.98, orange 0.87, yellow 0.96, green 0.98, cyan 1.02, blue 0.97, magenta 0.96; mean
hue change red 1.5, orange 7.8, yellow 8.1, green 0.8, cyan 4.7 deg.
MEASURED: not negligible; the LUT does not hide the clamp. It is the largest single difference found (dE ~3, orange/yellow hue ~8-10 deg,
orange chroma -13%). On the lattice a hue-preserving clip lowers final chroma in every sector (cyan ~0); on the card cyan is +2%.

---------------------------------------------------------------------------------------------------------------------------------

## C. Lattice quantization (64^3 nearest)

### C1/C2. Error vs continuous at every 8-bit input  (`audit_c.py` -> `results/C12_results.json`; reference = continuous result rounded to 8 bit)

`today`, abs error in LSB over all channels (mean / p95 / max) and dE (mean / p95 / max):

| method | gray ramp | saturated ramps (14) | random 2M | card (1860x2480) |
|---|---|---|---|---|
| nearest 64 (current) | 1.41/6/10; dE .72/2.5/12.5 | 0.92/6/25; .38/1.95/12.7 | 1.58/8/141; .66/2.47/25.3 | 1.55/8/135; **.59/2.28/23.8** |
| trilinear 64 | 1.18/4/7; .54/1.55/2.65 | 0.59/3/21; .27/1.15/2.81 | 0.75/4/107; .34/1.20/19.1 | 0.85/3/76; .35/1.06/13.9 |
| tetrahedral 64 | 1.33/4/7; .60/1.73/2.65 | 0.59/3/21; .27/1.13/2.89 | 0.73/4/108; .34/1.19/19.3 | 0.86/4/69; .36/1.17/12.7 |
| nearest 33 | 2.38/7/12; 1.17/2.6/13.7 | 1.63/9/40; .64/2.7/12.7 | 2.91/14/165; 1.19/4.27/29.5 | 2.89/12/160; 1.19/4.09/28.2 |
| nearest 128 | 0.88/5/8; .44/2.4/10.2 | 0.36/2/26; .15/1.12/4.05 | 0.76/5/135; .33/1.68/23.8 | 0.91/5/125; .37/1.9/21.9 |
| nearest 64 + index dither (+-2) | 5.36/15/37; 2.15/4.6/12.5 | 1.49/9/46; .61/2.8/13.7 | 2.21/11/154; .91/3.4/26.7 | 2.33/12/149; .89/3.7/26.8 |

Other params, nearest 64, card (LSB mean/p95/max; dE mean/p95/max): appdefault 0.86/3/22; .31/.74/8.5. vivid70 1.62/8/95; .65/2.7/17.8.
comic 2.83/14/135; 1.28/5.4/23.0 (comic gray ramp mean 6.8 LSB, p95 39: the continuous reference is tinted there, A1).

| method | table reads / px | table size (RGBA8) |
|---|---|---|
| nearest 64 | 1 | 1.00 MiB |
| tetrahedral 64 | 4 | 1.00 MiB |
| trilinear 64 | 8 | 1.00 MiB |
| nearest 33 | 1 | 0.14 MiB |
| nearest 128 | 1 | 8.00 MiB |
| nearest 64 + index dither | 1 (+ 64 B pattern, 3 clamps) | 1.00 MiB |

MEASURED: nearest-64 card error mean 1.55 LSB / dE 0.59 (p95 8 LSB / 2.3 dE). Interpolation roughly halves it (0.85 LSB, dE 0.35) at 4
(tetra) to 8 (trilinear) reads; tetra and trilinear are equal within noise. A 128 lattice gives a similar gain with 1 read at 8x the
memory (more cache misses). The +-2 LSB index dither is WORSE than plain nearest on every set (mean 2.3 vs 1.55 on the card) because
the table is steeper than 1 LSB per LSB in places; 33^3 doubles the error. The reference itself carries the A1/A5 truncation noise, so
"error" includes jumps the lattice cannot represent (that is why trilinear does not approach 0).
INTERPRETATION: speed is not the measurement here; the device pass is memory-bound at ~16.5 ms/frame for 1 read, so 4-8 reads is a
large cost. Tetra at 4 reads is the cheapest interpolating option measured. Not measured: actual cost on the device.

### C3. What survives the 16-level error diffusion  (`audit_c.py` -> `results/C3_results.json`)

FS16 per spec section 6 (C in `fs16.c`): q16 = ((v*240+2160)>>12)*17 (checked equal to Q[i]=((i*15+127)/255)*17 for 0..255), x16 error
numerators, weights 7/3/5/1, arithmetic shift, 8 strips at (k*W)/8, error rows restarted per strip. SIMPLIFIED: no temporal reuse
(prevSrc/prevOut), the stock aliasing quirk off, alpha ignored, full frame from row 0. Images: 1860x64 gradients (rows identical),
640x480 card crop. Low-pass = Gaussian sigma 3 px, 12 px border excluded. Columns: difference (LSB, mean / max) of LP(FS16(variant))
to LP(FS16(continuous)); and of LP(variant WITHOUT FS) to LP(continuous), which is the error before dithering. The control adds +-1 LSB noise to the
continuous image to show the noise floor of this comparison.

| image | variant | after FS16: mean / max | before FS (no dither): mean / max | max step of LP profile (R,G,B per px; cont. in brackets) |
|---|---|---|---|---|
| gray 0..255 | nearest 64 | 1.28 / 8.6 | 1.27 / 9.0 | 1.26, 1.26, 1.67 (1.03, 1.03, 0.93) |
| gray 0..255 | trilinear 64 | 1.03 / 6.7 | 1.03 / 6.3 | 0.75, 0.58, 0.87 |
| gray 0..255 | control | 0.10 / 0.98 | 0.06 / 0.32 | |
| pastel | nearest 64 | 3.83 / 36.9 | 3.83 / 36.8 | 7.5, 2.7, 2.3 (3.2, 1.5, 0.7) |
| pastel | trilinear 64 | 1.68 / 12.2 | 1.65 / 12.0 | 1.9, 0.7, 0.7 |
| red -> white | nearest 64 | 0.59 / 9.6 | 0.58 / 9.4 | 0.81, 1.80, 1.53 (0.43, 1.36, 0.56) |
| red -> white | trilinear 64 | 0.50 / 8.1 | 0.50 / 7.9 | 0.28, 0.61, 0.89 |
| card crop | nearest 64 | 0.36 / 10.0 | 0.37 / 9.9 | |
| card crop | trilinear 64 | 0.43 / 8.0 | 0.43 / 8.0 | |

Raw (pre-FS) longest identical run in the gradients, nearest 64: gray 36 px (continuous 8), pastel 186 px (69), red->white 398 (398).
MEASURED: the low-passed error after FS16 is the same size as before FS16 (1.28 vs 1.27, 3.83 vs 3.83 LSB). Error diffusion preserves
local means, so the lattice error is NOT buried by the dither. The noise floor of the comparison is ~0.1-0.3 LSB (control), so the
differences are real, not dither noise. Largest effects are in the pastel gradient (mean 3.8, max 37 LSB after low-pass; LP-profile
step up to 7.5 LSB per px vs 3.2) and gray (steps 1.3-1.7 vs 1.0). Whether this is visible on the panel is unverified.

---------------------------------------------------------------------------------------------------------------------------------

## D. Stage ordering and interactions

### D1. Stage trace, `today`, lattice  (`audit_d.py` -> `results/D1_results.json`)

Chroma ratio = sum of C after / sum of C before, points with input C > 0.02 (259,624). dL = mean OKLab L change x100.

| stage | overall ratio | dL | red | orange | yellow | green | cyan | blue | magenta |
|---|---|---|---|---|---|---|---|---|---|
| contrast 50 | **0.862** | -14.9 | 0.852 | 0.886 | 0.848 | 0.871 | 0.883 | 0.882 | 0.835 |
| brightness 50 | **0.942** | +16.1 | 0.943 | 0.914 | 0.980 | 0.939 | 0.951 | 0.896 | 0.974 |
| HSL vivid | **1.452** | +3.5 | 1.462 | 1.465 | 1.421 | 1.427 | 1.414 | 1.485 | 1.465 |
| OKLCh ok60 | **1.225** | +0.5 | 1.233 | 1.261 | 1.156 | 1.228 | 1.184 | 1.238 | 1.234 |
| stock LUT g_c001 | **1.122** | -0.7 | 1.060 | 1.235 | 1.047 | 1.102 | 1.169 | 1.201 | 1.099 |
| TOTAL input -> final | 1.619 | +4.4 | 1.535 | 1.846 | 1.430 | 1.579 | 1.644 | 1.746 | 1.616 |

By input-chroma band (ratio per stage: contrast / brightness / vivid / OKLCh / LUT; total): low (<0.05, 15,354 pts) 0.97 / 0.83 / 1.88 /
1.54 / 1.94, total 4.5; mid (117,392) 0.86 / 0.92 / 1.63 / 1.33 / 1.22, total 2.09; high (>0.15, 129,263) 0.86 / 0.96 / 1.36 / 1.16 / 1.04,
total 1.35. Mean absolute hue rotation per stage (deg, overall): contrast 4.0, brightness 6.0, vivid 2.6, OKLCh 4.2, **LUT 7.4**; LUT by
sector: red 4.1, orange 16.4, yellow 6.9, green 2.7, cyan **21.4**, blue 8.0, magenta 4.4.
Does the LUT undo the OKLCh boost? Final chroma with OKLCh on / off (the whole chain, ratio): red **1.048**, orange 1.239, yellow 1.053,
green 1.066, cyan 1.034, blue 1.049, magenta 1.051; final mean C x100 with/without OKLCh: red 23.9 / 22.8, orange 20.4 / 16.5, cyan 16.4 / 15.9.
MEASURED: contrast+brightness remove ~19% of chroma together (0.862 x 0.942 = 0.812); vivid adds 45%; OKLCh adds 22.5% at the stage, but
after the clamp and the LUT its net contribution to the final output is +3 to +6% in every sector except orange (+24%). The LUT adds
12% overall but also rotates hue (cyan 21 deg, orange 16 deg mean absolute).

### D2. Stock LUT characterization  (`lut_analysis.py <lut.bmp> <outdir>`; outputs `results/lut/g_c001.*`, `g_c002.*`: JSON, neutral CSV, sector CSV, PNG)

Run: `/opt/homebrew/bin/python3.14 -I audit/lut_analysis.py ~/Desktop/Bigme/work/shim/lut/g_c001.bmp audit/results/lut`
(any 512x512 8x8-tile BMP; standalone numpy + Pillow; bands by input L: dark < 0.45, mid < 0.75, light).

| property | g_c001 | g_c002 (Comic) |
|---|---|---|
| identity entries (exact / within 1 LSB) | 0.005% / 0.008% | 0.003% / 0.008% |
| mean / max abs deviation from identity | 33.4 / 160 LSB | 52.2 / 195 LSB |
| lattice shift dE mean / p95 / max | 9.05 / 17.2 / 24.6 | 14.3 / 25.9 / 41.7 |
| neutral axis | exactly neutral, L monotonic, max dL 0.096 | exactly neutral, monotonic, max dL 0.226 |
| mid gray 130 -> | 117 | 115 |
| overall chroma gain (ratio of sums) | 1.41 | 1.52 |
| gain by input chroma <0.05 / 0.05-0.15 / >0.15 | 2.08 / 1.66 / 1.28 | 3.85 / 1.97 / 1.27 |
| entries at 0 / 255 per channel (%) | R 25.2/14.9, G 16.0/9.5, B 15.4/24.0 | R 31.6/19.1, G 35.8/10.7, B 35.7/21.3 |
| corners R,G,B,C,M,Y out | 248,0,24 / 0,255,0 / 9,0,224 / 0,248,255 / 255,0,255 / 255,250,0 | 255,0,0 / 0,254,0 / 8,0,246 / 0,253,255 / 255,0,255 / 255,253,0 |

Chroma gain / mean hue rotation (deg) by sector x lightness band, g_c001 (dark / mid / light): red 1.32/+3.2, 1.35/+0.9, 1.49/-5.2;
orange 1.21/-13.9, 1.37/-13.2, 1.26/+5.5; yellow 0.98/-2.5, 1.23/-0.9, 1.21/-0.3; green 1.11/-0.7, 1.45/-0.9, 1.32/+0.3; cyan 1.97/+28.7,
1.80/+29.7, 1.28/+7.0; blue 1.56/-3.8, 1.59/+1.8, 1.54/-15.0; magenta 1.32/-2.2, 1.40/+1.7, 1.67/-0.3.
Sample colours through the stock sampling (g_c001; out RGB, chroma ratio, hue rotation deg, dL x100): skin (224,172,105) -> 240,181,76
1.32 / +6.6 / +3.1; (198,134,66) -> 214,124,42 1.26 / -7.6 / 0; (141,85,36) -> 142,58,14 1.28 / -15.1 / -4.7; (255,219,172) -> 255,234,159
(clips) / +20.3; browns (160,82,45) -> 189,49,24 1.56 / -12.3; (92,64,51) -> 88,33,19 1.90 / -10.5 / -7.2; pastel (173,216,230) -> 79,238,255
2.67 / -14.3; (230,230,250) -> 239,239,255 0.79; saturated red (255,0,0) -> 248,0,24 (0.98 / -1.7 / -1.2), orange (255,128,0) -> 255,60,0
1.27 / -19.1 / -7.9, (200,30,30) -> 255,0,9 1.27 / +9.3 dL. g_c002 is much harder: skin (224,172,105) -> 255,208,0; brown (101,67,33) -> 228,0,2;
all pastels and skins clip at least one channel. Full tables: JSON files.
MEASURED: neither LUT contains a near-identity region: both are a strong global transform (about 1.4-1.5x chroma, gain >2 at low
chroma), with neutrals preserved at lattice points but hue rotations of 13-30 deg in orange and cyan and +-15-20 deg around skin tones.
INTERPRETATION: g_c001 is stock behaviour we reproduce faithfully; its orange rotation (orange -13 deg, pure orange 255,128,0 -> 255,60,0)
and pure red picking up B (248,0,24) are properties of the LUT, not of our code.

### D3. What-if orders (offline, `today` as the base; `results/D3_results.json`)

| case | OKLCh clip % pts | gray max abs(B-R) | k->R->w 256 distinct / run | gray->R 256 distinct / run | lattice diff8 mean/p95/max | dE mean/p95/max | mean L shift x100 |
|---|---|---|---|---|---|---|---|
| current | 86.6 | 13 | 100 / 43 | 27 / 149 | - | - | - |
| (i) LUT before OKLCh | 98.3 | 19 (G-R 1) | 84 / 63 | 15 / 200 | 10.1/50/175 | 3.45/10.3/31.8 | +1.06 |
| (ii) curves on OKLab L only | 93.0 (incl. curve stage) | 13 (G-R 2) | 75 / 101 | 19 / 183 | 9.0/41/144 | 3.53/11.1/30.5 | -1.29 |
| (iii) no curves (con 0, bri 0) | 94.5 | 13 (G-R 13) | 92 / 69 | 21 / 176 | 10.0/46/214 | 4.13/14.3/39.5 | -1.73 |
| (iv) no stock LUT (lut 0) | 86.6 | **0** | 108 / 41 | 29 / 142 | 16.8/69/162 | 5.69/15.7/24.6 | +0.71 |

Mean final chroma x100 by input sector (red / orange / yellow / green / cyan / blue / magenta / all): current 23.9 / 20.4 / 18.7 / 26.5 /
16.4 / 28.1 / 28.9 / 24.8; (i) 24.8 / 20.3 / 19.1 / 27.0 / 17.2 / 28.5 / 29.8 / 25.4; (ii) 24.4 / 22.3 / 18.8 / 26.5 / 17.3 / 29.0 / 29.4 / 25.3;
(iii) 23.2 / 20.8 / 18.7 / 26.0 / 16.8 / 27.8 / 28.1 / 24.4; (iv) 22.6 / 16.5 / 17.9 / 24.1 / 14.1 / 23.4 / 26.3 / 22.1. Final channels at 0/255:
current 52.7%, (i) 71.8%, (ii) 55.1%, (iii) 55.0%, (iv) 49.7%.
Caveats: (ii) applies the same con/bri curve functions to OKLab L (clamped OKLab->sRGB where needed); (i)-(iii) keep the current
`lut_map`, so the gray tint stays; in (iii) G-R is also 13 (measured; mechanism not investigated).
MEASURED: no what-if lowers the OKLCh clip share (all raise it or keep 86.6%); none removes the flat red-ramp zone (run 41-200 steps);
dropping the stock LUT is the only option that removes the gray tint and it lowers every sector's chroma (orange -19%, blue -17%).
Per the brief, no statement about which looks better.

---------------------------------------------------------------------------------------------------------------------------------

## Ranked defects by measured size (today unless noted)

1. **OKLCh per-channel clamp (B)**: 86.6% of lattice points (34% of card pixels, 66% of chromatic ones) leave the gamut; hue shift
   mean 4.9 / max 19.9 deg (orange 11), chroma achieved 0.76 of requested; red gray->R ramp is one colour for 149 of 256 steps, black->R->white
   has a 43-step flat zone; survives the LUT: final dE 3.2 mean / 25 max vs a hue-preserving clip. REAL and largest.
2. **64-level nearest quantization is not hidden by FS16 (C)**: card mean 1.55 LSB / dE 0.59 (p95 8 / 2.3), pastel gradient low-passed
   error 3.8 mean / 37 max after FS16, equal to the error before FS16. REAL, medium; image-dependent.
3. **Gray tint from `lut_map` truncation (A)**: max 13 / mean 4.6 LSB blue (dE tint 1.9), only because the curves move gray off lattice.
   REAL, but small in dE; same formula as stock (assuming nearest sampling); not present in the table for vivid70/comic.
4. **0.99999994 saturated-channel artifact (A5)**: ~9% of lattice points sample the cell below the top cell; jump mean 1.8 / max 15 LSB.
   REAL, small; removing it changes the table by mean 0.10 LSB.
5. **FMA fragility (A5)**: 7 of 262,144 entries, one of 11 LSB. NEGLIGIBLE as measured.
6. Index dither (+-2 LSB) and 33^3 are worse than the current table (C); not defects, rejected options.

## Candidate fixes and measured side effects on the current look (numerical only)

| fix | removes | cost | measured change vs current `today` table |
|---|---|---|---|
| chroma-clip (or adaptive L0) in the OKLCh stage, table build only, no runtime cost | hue shift 4.9 -> 0 deg; red flat run 43 -> 4, gray->R 149 -> 9 | none at runtime | lattice dE mean 3.2 / p95 9.7 / max 25; final chroma -3 (red), -13 (orange), -3 (yellow), -5.5 (green), 0 (cyan), -4 (blue), -4 (magenta); orange/yellow hue 8-10 deg |
| tetrahedral lookup (4 reads) or trilinear (8) | quantization error halves (card 1.55 -> 0.85 LSB); gray tint 13 -> 0-1 | 4-8x table reads | vs current: dE mean 0.45 / p95 1.5 / max 6.0 (table-level); sector chroma <= +-0.7% |
| round R/G in `lut_map` (table build only, no runtime cost) | tint 13 -> 5 | none | dE mean 0.49 / p95 2.0 / max 7.0 |
| +eps on R/G LUT coordinate (table build only) | 0.99999994 -> cell 62 | none | dE mean 0.05 / p95 0.41 / max 3.8; red chroma +0.18% |
| 128^3 nearest | error mean 1.55 -> 0.91 LSB | 8 MiB table (1 read) | not looked at as a look change; the table is a finer sampling of the same function |

Not done / limits: panel visibility; stock GPU float/half behaviour (the continuous reference is float32 numpy); the nearest-vs-linear
stock sampling mode (A3); the shim's real timing; FS16 strip quirk and temporal reuse; the 64-lattice weighting of the lattice-wide stats
(B4 has a card-weighted check, the other tables are lattice-uniform).
