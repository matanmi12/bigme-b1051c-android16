# Color pipeline 2.0: experiments (2026-11-28)

Summary of the offline experiments. Every number here comes from the host tools in
`work/design/color-baseline/v2/` and the two camera-derived panel models. Nothing here has been seen on the physical
panel yet; that is the next step (DEVICE-TEST-PLAN.md).

Detail lives in two documents:

- EXPERIMENTS-pipeline-domain.md: changes inside the existing stage chain (independent of the front light), and the
  lattice-lookup experiment.
- EXPERIMENTS-panel-aware.md: tables built from the measured panel model (valid for one front-light mix each).

Inputs: PIPELINE-QUALITY-AUDIT.md (defects of the current pipeline), DONOR-FIRMWARE-COMPARISON.md,
CURRENT-STATE.md.

## 1. The two questions

**Why do newer Kaleido 3 devices look better?** The firmware comparison found no better colour algorithm to copy.
The donor LUTs are byte-identical to ours. HiBreak Pro Color 3.4.6 lowers its saturation defaults (70 to 30),
samples the LUT at cell centers, dithers on the GPU with a Bayer mask, and no longer has saturation, contrast or
brightness code in its SurfaceFlinger shader. B6 Color 2.2.6 keeps the stock design with a luminance-adaptive
contrast curve and raises two presets from 70 to 80. Both add a text-enhancement filter. The B651 kernel e-ink
driver is newer (v5.19 vs our v5.03). Panel, waveform and front-light differences cannot be read from the
firmware, so a hardware cause is neither confirmed nor excluded.

**How can our pipeline improve without losing the vivid look?** The audit found real losses in our own code, and
the experiments show what fixing them costs. No candidate beats `today` on every measure at once.

## 2. What limits the panel (Color-light model)

- Max chroma anywhere: C* about 22 (cold-light model: about 37). sRGB primaries are at C* 100-135.
- At the true red hue (h 40) the panel reaches C* 8.7. `today` gets C* 11.0 by letting red slide to h 15. The most
  red chroma available within 30 degrees of true red is 13.8.
- Blues and violets have unused room: C* 15 used by `today`, 22 available.
- Panel black is L* 51 under this light, so the whole tonal range is L* 51-100.

## 3. What is wrong with `today` (measured)

| Defect | Size | Fix tested |
|---|---|---|
| OKLCh stage clamps each channel separately | 86.6% of the lattice clamped; hue shift mean 4.9 deg, max 20; gray-to-red ramp: last 149 of 256 steps identical; all greens HSV 90-150 become one color | hue-preserving gamut compression (G1-G4) |
| 64-level nearest lookup | not hidden by the 16-level dither; pastel gradient steps 3.2 to 7.5 LSB | 128^3 nearest (8 MiB), tetrahedral (4 reads) |
| Stock LUT sampled by truncation | mid grays tinted blue by up to 13/255 | tetrahedral LUT sampling at table-build time |
| Saturated channel reads 0.99999994 | about 9% of lattice points sample the wrong LUT cell | small nudge |

`today` still wins on what the owner chose it for: chroma of reds (11.0), skin (8.5) and dark colors (9.9).

## 4. Candidates

Color-light model. C* = chroma; "adj dE" = smallest difference between neighboring saturated hues (higher = better
separated); "red run" = longest run of identical outputs on the 256-step gray-to-red ramp.

| Look | Family | Reds C* / hue | Skin C* | Dark C* | adj dE | Gamut volume | Red run | Hue error (CC) |
|---|---|---|---|---|---|---|---|---|
| today | reference | 11.0 / 15 | 8.5 | 9.9 | 0.3 | 10973 | 149 | 19.3 |
| off | reference | 9.9 / 22 | 3.8 | 8.3 | 7.5 | 11855 | 1 | 38.4 |
| cal_cl2b | rejected 26.10 | 8.5 / 43 | 4.9 | 4.8 | 2.5 | 10192 | - | 2.7 |
| G4_x120_150 | pipeline | 10.8 | 7.8 | 9.7 | 5.0 | 11154 | 15 | - |
| G4_x120_150+L | pipeline, neutral grays | 10.5 | 7.8 | 9.7 | 4.8 | 11253 | 9 | - |
| G3_k75_p60 | pipeline, lightness to cusp | 10.8 | 7.2 | 10.2 | 5.0 | 11160 | 9 | - |
| A | panel-aware | 11.0 / 30 | 7.2 | 9.4 | 2.6 | 9681 | - | 7.4 |
| F | panel-aware, more accurate | 10.1 / 37 | 6.5 | 7.8 | 2.0 | 9461 | - | 4.2 |

"-" = not reported in this form by that experiment.

Reading:

- **Pipeline family (G4).** Keeps reds within 2% and restores gradients and hue separation. Costs 8% skin chroma and
  about 3% chroma over the test card. Oranges stay orange instead of turning red-orange, which is the most visible
  change and may read as duller. Works the same under both light models.
- **Panel-aware family (A).** Same red chroma as `today` at a truer hue, pastels up from C* 7.6 to 11.4, hues
  separated. Costs 15% skin chroma and 12% gamut volume. Valid for one light only: a Color-light table viewed under
  cold light drops reds to 12-14 against 17 for `today`.
- Raising `ok_sat` to compensate does not help: the card-mean target leaves 93-96% of the lattice at the gamut
  boundary and turns skin gradients lurid.
- Hue-dependent gain curves do almost nothing once the mapping is hue-preserving. Full lightness compensation costs
  10% of card chroma.

## 5. Lattice lookup

| Variant | Reads/pixel | Card error (LSB mean) | Host time vs nearest-64 | Pastel step after dither (ideal 3.15) |
|---|---|---|---|---|
| nearest 64^3 (current) | 1 | 1.55 | 1.00 | 7.5 |
| nearest 128^3 (8 MiB) | 1 | 0.91 | 0.98-1.18 | 4.0 |
| residual-add / residual-gain | 1 | 1.28-1.53 | 2.7-3.7 | 6.2-7.1 |
| tetrahedral 64^3 | 4 | 0.86 | 6.3-7.9 | 2.1 |
| trilinear 64^3 | 8 | 0.85 | 8.0-9.0 | 1.9 |

Host timings are a scalar single-thread ratio on the Mac, not a device measurement. The only cheap candidate is the
128^3 table; whether an 8 MiB table fits the tablet's cache and the 16.5 ms pass has to be measured there.

## 6. Rejected

- Index dither of +-2 LSB before the lookup: worse than plain nearest on every set.
- 33^3 lattice for the runtime table: doubles the error.
- Reordering stages (LUT before OKLCh, curves on lightness only, no curves): none removes the flat red zone.
- Residual-correction lookups: barely better, 3x slower.
- Chroma-matching `ok_sat` on the card mean.
- One panel-aware table for all front-light mixes.

## 7. Limits

- The panel models come from a phone camera. They are relative, not lab colorimetry.
- The cold-light model's lightness is offset by about 8 L*; only its chroma was used.
- Models were measured with `smooth 0`; the daily default is `smooth 1`.
- Hue error is meaningless below about C* 6 (most skin patches under the calibration table).
- The soft-proof understates differences: the "dead reds" the owner saw are only moderately visible in it.
- The test card has one comic panel, one photo and 8 skin patches.
