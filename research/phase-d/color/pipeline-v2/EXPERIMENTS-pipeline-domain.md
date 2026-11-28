# Pipeline-domain look experiments (host-side, no device)

Date 2026-11-28. Question: can changes INSIDE the existing stage chain (all computed at table-build time, zero per-pixel cost) keep
`today`'s vividness while removing the defects found in PIPELINE-QUALITY-AUDIT.md (per-channel clamp, flat ramps, gray tint, collapsed
neighbouring hues)? Plus one runtime experiment on the lattice lookup. Everything is numerical or a panel-MODEL prediction.
**Nothing here proves a visible improvement on the physical panel**; the owner's eyes are the only ground truth.

Code (all under `work/design/color-baseline/v2/`, nothing existing was modified): `look_variants.py` (candidates),
`sweep_modelfree.py` (evaluation), `lookup_bench/` (`lookups.py`, `lookup_experiment.py`, `bench.c`), `tests/test_variants_look.py`,
`tests/test_variants_lookup.py`. Bulk data: `out/modelfree/` (`tables/*.npy` every candidate look, `match.json`, `pipe.json`,
`panel.json`, `summary_pipeline.md`, `summary_panel_color_cl2.md`, `summary_panel_cold_big.md`, `pareto.md`, `softproof/`, `strips/`,
`lookup/`).

Reproduce (all `/opt/homebrew/bin/python3.14 -I`, from `v2/`): `tests/test_variants_look.py`; `sweep_modelfree.py tables metrics summary
pareto` (about 12 min; `tables` is incremental over `match.json`); write `out/modelfree/recommended.json`, then `sweep_modelfree.py strips
sheets`; `lookup_bench/lookup_experiment.py` (about 2 min; compiles `bench.c` with `cc -O2`), `tests/test_variants_lookup.py`.

## 1. Candidates (`look_variants.py`; `today` = sat50 con50 bri50 mode4 oks60 okn20)

Stage = OKLCh stage between HSL vivid and the stock LUT. L,C,h = OKLCh of the stage input, s = oks/100, guard(C) = 1 if C >= okn/1000
else (C/n)^2. Cmax(L,h) = sRGB gamut boundary chroma (float64 bisection, 28 steps). x = C_req/Cmax.

| id | definition (default parameters) |
|---|---|
| G0 | reference: scale a,b by 1+s*guard, per-channel clamp. Byte-identical to golden `today` (test). |
| G1 | C_out = min(C_req, Cmax(L,h)); L and h kept. |
| G2 | C_out = Cmax * f(x), f(x)=x for x<=k else k+(1-k)tanh((x-k)/(1-k)); k in {0.6, 0.75, 0.9}. |
| G3 | G2, but L first moves toward the hue's cusp lightness Lc(h) by phi*w, w = guard*(1-f(x)/x); Cmax and f then use the new L. phi in {0.3, 0.6}. |
| G4 | ADDED (not in the task list, see 3.2): out = (1-b)*clamp result + b*G2 result in OKLab, b = smoothstep(xa, xb, x); (xa,xb) = (1.2,1.5), (1.1,1.35), (1.3,1.6), k=0.75. |
| V | vibrance: C_req = C*(1+s*guard*(1-C/Cmax)^q). s<=1 (oks 100, q=1) never leaves the gamut (x(1+s(1-x))<=1); oks 150/200 use G2 k=0.9 for the overshoot. |
| H | hue gain hg(h) multiplies the boost: 1+s*guard*hg(h); hg = 1 + sum A_i*raised-cosine bump((h-c_i)/w_i), chroma mode 0 all, 1 low/mid chroma (x<0.4..0.8 fade), 2 high chroma. |
| E | lightness compensation, 2 passes: pass 1 measures dL = L(stage out + LUT) - L(stage in); pass 2 shifts stage L by -lcomp*dL*wm(C), wm = smoothstep(.01,.04,C)*(1-smoothstep(.10,.20,C)) (mid-chroma only). lcomp 0.5 / 1.0. |
| L | lut_map tetrahedral over the stock 64^3 cube, channels within 1e-6 of 0/1 snapped to exactly 0/1 first (the 0.99999994 artifact). |

H curves (hand-chosen from the audit's sector numbers: after a hue-preserving clip orange loses 13%, reds 3-4%; panel: greens and
blue/violet collapse; skin should stay natural). Centres are OKLCh hue degrees; A = amplitude, w = half-width.
H1 red+magenta: (29, +0.30, 40), (329, +0.30, 40). H2 = H1 + blue/violet (272, +0.25, 50). H3 skin/orange low-mid chroma only:
(62, -0.40, 32, mode 1). H4 = H2 + H3. H5 = H4 + high-chroma orange (62, +0.50, 32, mode 2).

Tests (`tests/test_variants_look.py`, 0 failures): G0 == golden today byte for byte; determinism; black->black/white->white (stage and
table) and gray axis neutral before the LUT (spread < 2e-5) for every candidate; toggle L: full-table gray max|B-R| and |G-R| <= 1 over 256
grays (today: 13); stage hue preserved for G1-G3 (max 0.108 deg, see 3.1) vs G0 clamp 4.2 deg mean; knee identity below k, increasing,
<= 1; chroma non-decreasing in input chroma at fixed (L,h) for G1/G2 (G1 flat above x=1/gain by construction); vibrance s=1 stays in gamut;
hue curves periodic and smooth.

## 2. Results (MEASURED)

Definitions. "Card chroma" = OKLCh C x100 of the table output, weighted by the baseline card's pixel histogram over the 64^3 lattice
cells (what the nearest lookup sees; sector and hue of a cell = its lattice input colour; chromatic = input C > 0.02). Ramps = the 14
256-step ramps of audit B3 (black->P->white and gray128->P), longest run of identical outputs. Panel numbers = metrics.py on the panel
models. dE = CIE76 on predicted Lab.

### 2.1 Pipeline domain (`summary_pipeline.md` has all 48 looks)

| look | OKLCh-stage hue shift (deg) | card chroma vs today | red / orange sector | red ramp run kPw / gray>P | orange gray>P run | gray max B-R |
|---|---|---|---|---|---|---|
| today (G0) | 4.2 | 22.74 | 0 / 0 | 43 / 149 | 48 | 13 |
| today_nook | - | -9.7% | -6.0 / -22.0 | 4 / 9 | 9 | 13 |
| off | - | -50.5% | -44 / -52 | 1 / 1 | 1 | 0 |
| G1 | 0.0 | -4.2% | -3.6 / -13.5 | 4 / 9 | 9 | 13 |
| G2 k.75 | 0.0 | -4.0% | -3.4 / -14.1 | 4 / 10 | 9 | 13 |
| G2 k.60 / k.90 | 0.0 | -3.8% / -4.3% | -2.3 / -14.3, -3.7 / -13.6 | 5 / 10, 4 / 15 | 9 | 13 |
| G3 k.75 phi .6 | 0.0 | -2.2% | -1.6 / -10.2 | 4 / 9 | 9 | 13 |
| G4 (1.2,1.5) | 0.4 | -3.1% | -1.5 / -9.6 | 4 / 15 | 9 | 13 |
| G4 (1.3,1.6) | 0.7 | -2.9% | -0.8 / -8.9 | 4 / 15 | 9 | 13 |
| G4 (1.2,1.5)+L | 0.4 | -3.7% | -0.8 / -10.2 | 3 / 9 | 16 | 0 |
| G2 k.75 + E50 | 0.0 | -6.9% | -3.8 / -14.7 | 5 / 9 | 9 | 13 |
| V oks100 | 0.0 | -3.6% | -2.4 / -15.9 | 4 / 10 | 9 | 13 |
| V oks150 (G2 k.9) | 0.0 | -1.9% | 0.0 / -13.0 | 4 / 17 | 9 | 13 |
| G0 + H4 | 4.6 | +0.9% | +1.1 / +1.5 | 55 / 158 | 24 | 13 |
| G0 + L | 4.2 | -0.7% | +0.6 / -0.8 | 43 / 142 | 9 | 0 |

Other measured facts.
* Lattice share requested out of gamut: today 87% (audit 86.6%); vibrance s=1: 0.2%. For G1-G3 the same 87% is where C_req > Cmax; G1 flattens
  them to the boundary, G2 compresses 93%.
* Final-output hue shift (stage + stock LUT, card weighted, deg, red/orange/yellow/green/cyan/blue/magenta): today 7.4/19/9.2/4.3/24/9.4/3.9;
  G1 6.9/12/1.5/3.5/27/8.5/2.8; G4 7.6/13.5/1.4/3.4/25/8.5/3.0. Hue-preserving staging removes the yellow and part of the orange shift; the
  LUT's own rotation (cyan 24-27, orange 11-13 deg) stays.
* Lightness (OKLab x100, mean over patches, relative to the stage input = effect of boost + LUT): skin today -1.5, pastels -5.7. G2 -1.7 / -3.7,
  G2+E50 -0.8 / -2.6, G2+E100 +0.5 / -0.9 (but card chroma -10.2%).
* Remaining flat runs: the 14-ramp worst run falls from 149 to 81 (G1/G2/G4) and the 81 are the gray>green and gray>magenta ramps. Cause:
  the pre-LUT stage still has 57 / 54 distinct colours over the 64 cells; the stock LUT collapses them to 32-33 (checked per stage). Not fixable in
  the OKLCh stage; it is in g_c001.
* H curves: on every hue-preserving map the hue gain changes almost nothing on the panel (G2+H4 vs G2: reds 10.9/10.9, skin 6.9/6.9, gamut volume
  +0.1%), because the colours it would help are already boundary-limited; on the clamp (G0+H4) skin C* +0.4 but the red-ramp run worsens 43 -> 55.
* Toggle L moves the table by mean 0.87 LSB (audit) and fixes the gray tint exactly (13 -> 0), but the PANEL model predicts gray chroma vs `off`
  going UP, 1.16 -> 1.53 C* (color_cl2), 2.66 -> 3.24 (cold_big): the panel's own gray point is not neutral, and today's blue tint partly cancels it.

### 2.2 Chroma-matched ok_sat (`match.json`; target = today's card chromatic chroma 22.74, red sector 22.76, orange 19.96)

| candidate | oks matching card mean | card value | oks matching red sector | orange sector |
|---|---|---|---|---|
| G1 | 184 (not exact, see below) | 22.63 | 123 | not reachable (max 18.00) |
| G2 k.60 / k.75 / k.90 | 196 / 192 / 188 | 22.64 / 22.63 / 22.64 | 144 / 128 / 123 | not reachable (max 17.93-17.98) |
| G3 k.75 phi .3 | 126 (exact) | 22.73 | 95 | not reachable (max 18.88) |
| G3 k.75 phi .6 | 93 (exact) | 22.74 | 71 | 185 (exact) |
| G4 (1.2,1.5) | 173 | 22.75 | 123 | not reachable |
| V oks150 | not reachable (max 22.39) | | 144 | not reachable |
| G2 k.75 + H4 | 164 | 22.63 | 119 | not reachable |
| G2 k.75 + E50 | not reachable (max 21.84) | | 148 | not reachable |

"Not exact" = the quantity saturates below today's value (max 22.69 for G1 at oks 200): the first scan step reaching 99.5% is given. A hue-preserving
map cannot reach today's card chroma by gain alone, because today gets part of its chroma from the clamp's hue rotation along the gamut boundary.
Matching costs: at those oks 93-96% of the lattice is boundary-limited, mid-chroma colours are pushed far beyond today (skin gradient in
`strips/skin_gradient.png` turns saturated red-orange for G4@cmC173), and panel numbers do not improve (reds 10.9, skin 7.0, same as oks 60 G2). Matching
the card mean is therefore not a useful target; matching the red sector (oks 71-148) is cheap and changes the panel numbers by <= 0.1 C*.

### 2.3 Panel simulator (`summary_panel_*.md`; color_cl2 first, cold_big in brackets where a reversal appears)

| look | reds C* | skin C* | dark C* | S=1 min adj dE | S=1 min pair dE | S=.5 min adj dE | gamut vol | pastel C* | CC hue err |
|---|---|---|---|---|---|---|---|---|---|
| today | 11.0 | 8.5 | 9.9 | 0.3 | 0.0 | 2.0 | 10973 | 7.6 | 19.3 |
| today_nook | 10.3 | 5.7 | 9.5 | 5.0 | 4.7 | 2.1 | 11093 | 5.5 | 18.8 |
| off | 9.9 | 3.8 | 8.3 | 7.5 | 7.5 | 1.3 | 11855 | 1.8 | 38.4 |
| G1 | 10.9 | 7.0 | 9.7 | 5.0 | 4.7 | 2.1 | 11154 | 6.3 | 18.7 |
| G2 k.75 | 10.9 | 6.9 | 9.7 | 5.0 | 4.7 | 2.1 | 11151 | 6.2 | 18.5 |
| G3 k.75 phi.6 | 10.8 | 7.2 | 10.2 | 5.0 | 4.7 | 2.8 | 11160 | 7.0 | 18.0 |
| G4 (1.2,1.5) | 10.8 | 7.8 | 9.7 | 5.0 | 4.7 | 2.1 | 11154 | 6.7 | 18.4 |
| G4 (1.3,1.6) | 10.6 | 8.0 | 9.7 | 5.0 | 4.7 | 2.1 | 11123 | 7.2 | 18.0 |
| G4 (1.2,1.5)+L | 10.5 | 7.8 | 9.7 | 4.8 | 4.8 | 2.1 | 11253 | 6.5 | 17.8 |
| G2 k.75 + E50 | 11.2 | 6.6 | 9.7 | 5.0 | 4.7 | 1.7 | 11237 | 5.5 | 18.7 |
| V oks100 | 10.5 | 6.6 | 9.7 | 5.0 | 4.7 | 2.1 | 11166 | 6.2 | 18.6 |
| G4 (1.2,1.5) @cmC173 | 10.9 | 7.0 | 9.7 | 5.0 | 4.7 | 2.1 | 11150 | 6.3 | 19.7 |

cold_big (reversals / notable): today reds 17.1, skin 10.6, dark 17.7, S=1 min adj 0.5, volume 27172. G4 (1.2,1.5): reds 16.6, skin 10.0, dark 16.3 (-8%),
adj 10.2, volume 27276. G3 phi.6: dark 17.2 but volume 26810 (-1.3%: REVERSAL vs color_cl2 +1.7%). G2+E50: reds 16.8, skin 8.1, volume 27344.
G4+L: reds 16.3. Gray tint with L: 2.66 -> 3.24.

### 2.4 Pareto / dominance (`pareto.md`; color_cl2; reds C*, skin C*, dark C*, S=1 min adjacent dE, volume up; red-ramp run, gray tint down)
* Non-dominated set: 16 of 48. **No candidate dominates today** (today itself is on the front because of skin C* and, with G0+H4, reds/skin).
* >= today on reds, skin AND dark C* and volume: none. The only candidates >= today on reds C* and volume are the E variants (G2+E50 reds 11.2,
  volume 11237) and they lose skin C* (6.6) and card chroma (-6.9%).
* Within 0.5 C* on reds/skin/dark and 1% volume, S=1 min adjacent dE +0.5 and red-ramp run < half: G4 (1.3,1.6) only. With a loose 1.0 C* /
  2% tolerance: G4 (1.2,1.5), (1.1,1.35), (1.3,1.6), G4 (1.2,1.5)+L.
* What every gradient-restoring candidate loses: skin C* (-6% G4 1.3/1.6 ... -19% G2), dark C* about -2%, pastel C* (-5% ... -18%), reds -1..-4%, card
  chroma -2.2 ... -6.9%, orange sector -9 ... -15%. What it gains: S=1 min adjacent dE 0.3 -> 5.0, min pairwise 0.0 -> 4.7 (greens no longer one colour),
  volume +1.3 ... +2.6%, red-ramp run 43 -> 4, gray>red run 149 -> 9-15.

### 2.5 Recommended set (color_cl2 numbers next to today; cold in brackets where it differs notably)

| candidate | one-line characterization |
|---|---|
| `G4_x120_150` | today with gradients restored: reds -2% (10.8), skin -8% (7.8), dark -2%, S=1 adj dE 0.3 -> 5.0, volume +1.6%, red ramp run 43 -> 4, card chroma -3.1%. Cold: skin 10.0 vs 10.6, dark -8%. |
| `G4_x130_160` | closest to today: reds -4% (10.6), skin -6% (8.0), pastel 7.2 (-5%), volume +1.4%, same ramps; card -2.9%, orange -8.9%. |
| `G4_x120_150+L` | same + neutral grays (B-R 13 -> 0): volume 11253 (+2.6%), reds 10.5 (-4.5%); panel gray C* up 1.16 -> 1.53. |
| `G3_k75_p60` | lightness freedom: dark C* 10.2 (+3%, cold 17.2 vs 17.7 still -3%), S=.5 adj dE 2.8, card -2.2%, skin 7.2 (-15%); cold volume -1.3% (reversal). |
| `G2_k75+E50` | lightness-compensated: reds 11.2 (+2%), volume +2.4%, skin lightness effect halved; skin C* -22%, pastel 5.5, card chroma -6.9%. |
| `G4_x120_150@cmC173` | card-chroma matched (oks 173): card 0.0%, red sector +3.6%, orange -9.3%; panel numbers = G2 (skin 7.0); pushes mid-chroma far beyond today (lurid skin gradient). Shown as a warning, not a candidate. |

### 2.6 Images (I opened every PNG; descriptions are of what I saw)
* `strips/ramp_R.png`, `ramp_orange.png` (pipeline output, no panel). Today's black>red>white ramp has a long flat deep-red zone and pink highlights; the
  candidates show a distinct peak at pure red and a smooth pastel fade; banding in all rows is the 64-cell lattice (visible 4-step bands, G3 shows a
  darker first column). On gray>red every row saturates to full red by about a quarter of the ramp; today is one flat colour afterwards, G4 keeps faint
  steps. IMPORTANT: today turns the ORANGE ramp red-orange (hue shift ~11 deg); the hue-preserving candidates keep it orange and visibly less saturated.
  The owner values rich reds/warm colours: this is the single most visible change and may read as a loss.
* `strips/pastel.png`: today's pastel pink->blue gradient becomes hot pink -> cyan with about 15 hard bands; all candidates keep the bands and nearly the
  same hues (G2+E50 is lighter and paler; cmC173 is more magenta). No candidate removes the banding (lattice domain).
* `strips/skin_gradient.png`: all rows turn light skin into saturated orange (the pipeline over-drives to compensate the panel); G4 ~ today, G2+E50 lighter
  and less saturated, cmC173 becomes red. No blotches seen, but the 64-level banding is obvious in the mid-tones for every row including today.
* `strips/region_comic.png`: today's sun is orange and the house crimson; candidates give a yellow sun and pure red house (hue-preserved), same cyan/azure
  sky, neon green hills. `region_photo.png`: practically indistinguishable at thumbnail size; all rows (including today) tint the near-white background
  lilac-blue (the blue-violet gray tint), cmC173 more magenta; +L not visibly different.
* `softproof/*_color_cl2_absolute.png` (panel model, absolute): the model panel is pale and low-contrast for every look. Hue patch rows: today's three
  greens are one colour; candidates show light green / gray-green / teal; blue and violet separate more. S=.5 row: candidates are paler than today
  (cream/white where today still has a tint), matching the pastel C* loss. Skin row: G4 ~ today, G3 and E50 slightly paler. Comic: today's sun is a gray
  beige, candidates a warmer cream-yellow, greens lighter. No tinted-gray artifact visible at this scale; blotchy skin not seen.

## 3. Interpretation (not measured)

3.1 The per-channel clamp earns today most of its skin/orange vividness by rotating hue along the gamut boundary; every hue-preserving map pays for the
restored gradients in skin and pastel chroma, and the loss is not recoverable by raising oks (saturation of Cmax). The blend G4 (clamp for mild overshoot,
soft knee for strong overshoot) is the cheapest trade found: it keeps 92-94% of today's skin chroma and still removes the red flat zones (the flat zones sit
at x0 >= ~0.78, skin at 0.69-0.77). The 0.1 deg hue exceptions of G2 k.6 are two dark-blue lattice points where the OKLab gamut is not convex (R dips below 0 between
mid chroma and the boundary), so the bisection boundary is not the first exit.
3.2 G4 was added after the first sweep (G1-G3 all gave skin C* 6.9-7.2 vs 8.5); it is the only candidate that comes within the tolerance band.
3.3 Gradient restoration improves the pipeline output numerically (flat runs, adjacent-hue dE). Whether the owner sees it is unknown; the orange->red
hue shift removal and paler S=.5 pastels may read as "duller", which the owner counts as failure.
3.4 The remaining 81-step flats in green/magenta and the 64-cell banding are not pipeline-stage problems (LUT, lookup).

## 4. Lookup experiment (`lookup_bench/`, `out/modelfree/lookup/`)

Applied to the `today` table; reference = continuous pipeline at every 8-bit input; sets as audit C (gray ramp, 14 saturated ramps, random 2M, card).
Residual variants use fixed point: resq = round((v - q*255/63)*64); add = (resq+32)>>6, gain = (g32*resq+1024)>>11. Gains = trace(J)/3 of the continuous
pipeline's diagonal derivatives at each lattice colour (central difference, 1 LSB), in 1/32 steps in the alpha byte (mean 0.99, 26% of entries 0, max 7.97);
resgain_ch2 = 3 x 2-bit per-channel classes with 4 shared levels (1/32 units 1, 52, 102, 180, k-means). cellmean64 = table = mean of the continuous output over each
cell's 8-bit preimage (a build-time-only change). C results match numpy bit-exactly on the card for every variant (test).

| variant | reads | card LSB mean/p95/max | card dE mean/p95/max | random LSB mean/p95 | ramps dE mean/max | ns/px card | ns/px noise |
|---|---|---|---|---|---|---|---|
| nearest64 | 1 | 1.55 / 8 / 135 | 0.59 / 2.3 / 23.8 | 1.58 / 8 | 0.38 / 12.7 | 0.65 (x1.00) | 0.91 (x1.00) |
| cellmean64 | 1 | 2.82 / 8 / 110 | 1.17 / 2.8 / 19.8 | 1.50 / 7 | 1.07 / 11.2 | 0.65 (x0.99) | 0.91 (x0.99) |
| nearest128 (8 MiB) | 1 | 0.91 / 5 / 125 | 0.37 / 1.9 / 21.9 | 0.76 / 5 | 0.15 / 4.1 | 0.64 (x0.98) | 1.08 (x1.18) |
| resadd | 1 | 1.53 / 7 / 136 | 0.54 / 2.0 / 24.0 | 1.81 / 7 | 0.42 / 5.1 | 1.84 (x2.82) | 2.45 (x2.69) |
| resgain | 1 | 1.48 / 6 / 135 | 0.54 / 2.1 / 23.8 | 1.61 / 7 | 0.36 / 4.5 | 2.09 (x3.20) | 2.85 (x3.13) |
| resgain_ch2 | 1 | 1.28 / 6 / 135 | 0.49 / 2.2 / 23.8 | 1.35 / 7 | 0.36 / 5.5 | 2.38 (x3.65) | 3.16 (x3.47) |
| tetra64 | 4 | 0.86 / 4 / 69 | 0.36 / 1.2 / 12.7 | 0.73 / 4 | 0.27 / 2.9 | 5.15 (x7.87) | 5.73 (x6.29) |
| trilinear64 | 8 | 0.85 / 3 / 76 | 0.35 / 1.1 / 13.9 | 0.75 / 4 | 0.27 / 2.8 | 5.89 (x9.01) | 7.33 (x8.04) |

After FS16 (low-passed sigma 3 px; mean / max difference to low-passed FS16 of the continuous pipeline, LSB; largest low-passed step per pixel on the
gradient, continuous = 1.03 gray, 3.15 pastel):

| variant | gray mean/max | gray max step | pastel mean/max | pastel max step | card crop mean/max |
|---|---|---|---|---|---|
| nearest64 | 1.28 / 8.6 | 1.67 | 3.83 / 36.9 | 7.51 | 0.36 / 10.0 |
| cellmean64 | 1.31 / 4.9 | 1.11 | 3.50 / 24.6 | 6.35 | 1.92 / 12.2 |
| nearest128 | 0.80 / 6.1 | 1.25 | 1.76 / 23.8 | 3.96 | 0.30 / 5.7 |
| resadd | 1.34 / 7.4 | 1.36 | 3.82 / 36.0 | 7.06 | 0.52 / 12.1 |
| resgain | 1.87 / 12.6 | 2.18 | 3.57 / 28.0 | 6.33 | 0.46 / 11.0 |
| resgain_ch2 | 1.71 / 11.4 | 2.35 | 2.71 / 28.9 | 6.20 | 0.40 / 10.0 |
| tetra64 | 1.20 / 6.7 | 0.57 | 1.63 / 10.1 | 2.13 | 0.43 / 6.1 |
| trilinear64 | 1.03 / 6.7 | 0.87 | 1.68 / 12.2 | 1.85 | 0.43 / 8.0 |

Timing is an INDICATIVE HOST RATIO (single thread, Apple-silicon Mac, -O2 scalar C, 1860x2480 RGBA, min of 27 runs), NOT a device measurement; the
device is a Cortex-A78/A55 SoC and the pass there is memory-bound (about 16.5 ms/frame for 1 read), so compute-heavy variants may cost relatively less
there and a larger table (nearest128: 8 MiB vs 1 MiB) relatively more. nearest128 on noise costs x1.18 (cache misses).

MEASURED: the residual variants barely reduce error (card mean 1.55 -> 1.53 / 1.48 / 1.28 LSB; max unchanged at 135) and only help on smooth ramps
(dE max 12.7 -> 4.5-5.5); after FS16 they are no better (gray and pastel steps worse for resgain). cellmean64 trades smooth-region accuracy for edge
accuracy (card mean worse). nearest128 halves the error (0.91 LSB, ramps dE max 4.1) at the same host speed; tetra/trilinear give the best
low-passed results (pastel step 2.1 / 1.9 vs 7.5 for nearest64) at 6-9x host time.
INTERPRETATION: the large maxima (>100 LSB) come from discontinuities of the continuous reference itself (the stock LUT's R/G truncation and cell flips), which no
smooth correction can follow, so locally-linear residual terms have little to fix; the lattice is too coarse only on smooth gradients, where nearest128
(1 read) or tetra (4 reads) work. Of the 1-read ideas, **nearest128** is the one worth a device try (needs an 8 MiB table; check cache behaviour and the 16.5 ms budget).
The residual ones cost 3x on the host for little gain: not worth it.

## 5. Rejected / negative results
* G1 plain clip as the default: flat above x=1/gain, loses 19% skin chroma (same as G2); superseded by G4.
* G2 k choice (0.6/0.75/0.9): differences <= 0.1 C* except k=.6 (reds 10.3). Knee shape barely matters; k=.75 kept.
* Hue gain curves H1-H5: no measurable effect with a hue-preserving map; with the clamp they worsen ramps. Dropped.
* E (lightness compensation) at 100%: costs 10% card chroma and pastel/skin chroma, lowers gamut chroma of cyan/blue/magenta by 12%; 50% is the most I would try.
* Vibrance: card chroma -1.9..-3.6%, orange -12..-19%, pastel C* 6.1 (-20%); no better than G4 on any listed objective.
* Chroma-matching on the card mean: see 2.2; not reachable for G1/G2 without saturating everything.
* Residual-add / residual-gain / ch2 / cellmean lookups: see section 4.

## 6. Limits
* Card-weighted statistics use lattice cells, not exact pixels; sectors by lattice input hue. The card has one photographed poster; skin = 8 synthetic patches.
* Panel numbers are model predictions (color_cl2 trustworthy to about 2 deg / 1 C* on group metrics; cold_big L* unreliable) and sets are small (12 hues, 8 skin
  patches). Reversals between the models are listed but not resolved.
* The two-pass E and the G3/G4 parameters were chosen by hand from one sweep; there is no optimizer and no held-out check.
* Soft-proof sheets are absolute renderings of a pale model panel; they cannot show front-light or e-ink dithering.
* Timing is host-only, scalar, -O2. No device access was used.
