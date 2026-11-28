# Color pipeline 2.0: design (draft, 2026-11-28)

Status: **draft, not validated on the panel.** No shim code has been changed. The eye test in
DEVICE-TEST-PLAN.md decides which of the parts below get built. Until then the live pipeline stays as it is.

## 1. What the design has to respect

- The owner prefers `today` (vivid 50 + contrast 50 + brightness 50 + `ok_sat` 60 + stock LUT) over a hue-accurate
  table. Chroma of reds, skin and dark colors is what `today` wins on.
- No offline candidate beats `today` on every measure (EXPERIMENTS.md section 4). Every option is a trade, so each
  part is a knob that is off by default, and the eye decides.
- All new math runs when the 64^3 table is built. Per-pixel cost stays one table read.
- With every new knob at its default the tables must be byte-identical to today's. The host harness and golden
  tables in `work/design/color-baseline/v2/` check that.

## 2. Parts

### Part A: gamut compression in the OKLCh stage (knob `gamut`)

Replaces the per-channel clamp at the end of `srgb_from_oklab()` when the knob is non-zero.

| Value | Behavior |
|---|---|
| 0 (default) | today's per-channel clamp |
| 1 | G4: clamp for mild overshoot, soft knee for strong overshoot, blended in OKLab (prototype `G4_x120_150`) |
| 2 | G3: soft knee with lightness moving toward the hue's cusp (prototype `G3_k75_p60`) |

Prototype: `work/design/color-baseline/v2/look_variants.py`. The gamut boundary Cmax(L, h) is found by bisection,
which is acceptable inside a table build (about 262k points); expect the build to take a few times longer than the
current 80-130 ms. If that is too slow on the tablet, precompute a small Cmax(L, h) table once.

Expected effect (model): saturated hues separate again (adj dE 0.3 to 5.0), the flat red zone shrinks from 149 to
15 steps, reds -2%, skin -8%, oranges stay orange. Independent of the front light.

### Part B: stock LUT sampling (knob `lut_interp`)

0 (default) = truncate R/G as today. 1 = tetrahedral sampling of the 64^3 stock LUT plus the saturated-channel
nudge. Removes the blue tint of mid grays (13/255) and the wrong-cell sampling of saturated colors. Bigme's own
B651 3.4.6 firmware samples at cell centers. Changes the overall look by dE 0.45 on average.

Open: the panel model predicts slightly MORE gray chroma on the panel with neutral grays, because the tint partly
cancels the panel's own cast. Decide by eye on a gray ramp and on text.

### Part C: panel-aware table as a strength, not a switch (knob `cal_strength`, 0-100)

Today `cal` replaces every stage (early return in `process_px()`). Proposed:

- `cal_strength` 100 (default when `cal` > 0): unchanged behavior.
- Below 100: evaluate both paths at the lattice point, the normal stage chain and the table, and mix them in OKLab
  by the strength. The two results are in the same domain (panel input RGB), so the mix is well defined.
- Sample the 33^3 table tetrahedrally instead of trilinearly, so the gray axis stays exactly neutral between
  lattice nodes (trilinear leaves 3-7 codes of tint).
- Add the table file's size and mtime to the cache key, so an edited file reloads without changing `cal`.

The table itself is built offline by `v2/build_look.py` (hue warp strength alpha, tone reference, dark guard). It
is valid for one front-light mix. If this part is adopted, E-Ink Control needs one table per light preset and has
to switch `cal` with the preset; a table for the owner's daily light (cold 212 / warm 0) needs a new panel
measurement, ideally under `smooth 1`.

### Part D: finer lattice (knob `lattice`, 64 or 128)

128^3 nearest halves the lookup error at one read per pixel but needs 8 MiB per table set (16 MiB for the two
cached sets) and an 8x longer build. Only worth building if the banding is visible on the panel and a device
measurement shows the pass stays near 16.5 ms. Lowest priority.

### Not planned

- Text enhancement like the donors' `textEnhance` shader. It is a 13-tap neighborhood filter, cannot be baked into
  a color table, and would add a full per-pixel pass on the CPU. Separate feature, separate decision.
- Luminance-adaptive contrast (B6 Color). Could be baked into the table; no evidence yet that it helps here.
- Per-frame content analysis.

## 3. Integration points

| Where | Change |
|---|---|
| `work/shim/hwcshim.cpp` `ColorParams` | new int fields (gamut, lut_interp, cal_strength); they are part of the table cache key automatically |
| `refresh_knobs()` | read `vendor.debug.hwc.shim.{gamut,lut_interp,cal_strength}` with defaults 0, 0, 100 |
| `srgb_from_oklab()` / OKLCh block of `process_px()` | Part A |
| `lut_map()` | Part B |
| `process_px()` cal early return, `cal_map()`, `cal_load()` | Part C |
| `color_select()` | fast modes: keep whatever `vivid_fast` already decides; no new rule |
| E-Ink Control (`Eink.java`, `Profiles.java`, `MainActivity.java`) | only after the eye test: one "Color 2.0" choice per profile mapping to the knobs; no new app |
| `post-fs-data.sh` | no change until a look is chosen |

Before editing: copy the source to `backups/hwcshim-pre-colorv2-<date>.cpp`. Check `module.prop`,
`work/rom/payload.json` and the APK names in `work/app/` before picking version numbers.

## 4. Tests

Host (exist already, `work/design/color-baseline/v2/tests/`): numpy port vs the real C++ on 12 parameter sets (0
differing bytes), identity when off, black/white endpoints, gray axis, channel order, cal file missing or wrong
size, candidate invariants (hue preserved, monotonic ramps, determinism).

To add with the patch: re-extract the color block from the patched source, rebuild the harness, and require the
12 golden tables byte-identical with all new knobs at default; one golden per new knob value against the Python
prototype; alpha byte stays 0xff; cache invalidation when a knob or the table file changes.

Device (after approval): `tools/scripts/bench/colorbench.sh` with the swipe at x=1500 (the list pane in the RTL
Settings layout; the script still uses 300) for the color-pass time and commit rate in Regal and Fast, the `perf`
knob for per-commit timing, table build time from the `colour tables:` log line, and a profile switch between two
apps with different color settings. Regression pass over pen, keyboard refresh, sleep picture, manual and
automatic GC16, per-app refresh.

## 5. Risks and rollback

| Risk | Handling |
|---|---|
| The owner prefers `today` to every candidate | Nothing ships; knobs stay off. Parts B and D can still be judged alone. |
| Longer table build delays the first frame after a profile switch | Measure; precompute Cmax table; two cached sets already exist |
| Panel-aware table used under the wrong light | Tie `cal` to the light preset, or do not ship Part C |
| Device float results differ from the host (FMA) | 7 of 262,144 entries today, one by 11 LSB; accepted |

Rollback at any time: set the knob to 0 (runtime), or reboot; the module's defaults do not change until a look is
chosen.
