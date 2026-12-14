# pixel_interp (per-pixel tetrahedral sampling): slowdown audit and "still-only" design

Date 2026-12-06. Research only: no builds, no device access, no edits to existing source.
Source audited: `work/color-lab-20261206/patched/shim/hwcshim.cpp` (= production 0.1.60 `work/shim/hwcshim.cpp` + `ink-color-lab/pixel-interp.patch`; all line numbers below refer to the patched file).
Bench data: `work/color-lab-20261206/bench/` (blk1..4, ABAB, pi0/pi1).

## Decisions 2026-12-06 (owner)

These override anything below that says otherwise; superseded rules are marked "SUPERSEDED 2026-12-06" in place (text kept).

1. **Page turns: no added latency anywhere.** Every vendor commit is converted with **nearest**, always (page turn, app open, small taps, text pauses, scroll, video, keyboard). Tetra runs **only** in the settled "retetra" pass (2.2): settled refresh (`gc16_req`, auto N-th page turn), scroll end, wake, vendor GC16 (`mod.mode == 4`, `scroll_clean 0`). That pass is interruptible (bands, bail-out on `g_commit_waiting`), adds **no extra panel update** (it rides on the refresh that happens anyway) and unfinished rows stay nearest. Consequences for the design: `tetra_ok` in 2.1 loses its "first commit after >= 400 ms quiet" branch; the `still_gap_ms` rule (400 ms), the optional row cap (`pixel_interp_rows`) and the "first frame of a scroll gets tetra" worry (4.2/4.5 Q2, Q6) become moot and can be dropped from the implementation. Open question 3 (idle upgrade, knob value 3) is unchanged and stays optional.
2. **Pen: no app-specific rules.** The owner draws in many apps (now Google Keep). Rule: while the refresh mode in force for the foreground app is **Pen**, tetra is off (nearest everywhere, including the pen settle and any retetra pass).
   - *What "Pen mode" is:* it exists as a distinct refresh mode. `Eink.PEN = 1029` (`work/app/einkctl/src/org/b1051c/einkctl/Eink.java:188`), entry 7 of `MODES` / "Pen (ink layer)" in `MODE_NAMES` (l.189-193), selectable globally (Refresh mode tile, `TileRefresh.java`) or per app (profile field `refresh`, `Profiles.resolve`). It is a stored value only: `Eink.modeCmd` (Eink.java:222-229) turns it into `vendor.xrz.global_refresh_mode 178` (the app runs in Fast) plus **`vendor.debug.hwc.shim.ink 1`**; any other mode writes `ink 0`. `Profiles.apply` (Profiles.java:271) calls `modeCmd` whenever the effective mode of the foreground app changes, so `ink` follows the per-app/global resolution with no app list in the shim.
   - *Cheap shim detection:* read `vendor.debug.hwc.shim.ink` in `refresh_knobs` (the shim already polls its `vendor.debug.hwc.shim.*` knobs there) into an atomic `g_ink_mode` (one int load in the commit path, no extra property read per commit). The ink thread already reads the same prop (`ink_knobs()`, hwcshim.cpp:3207; `k.enable`), so both agree. Do **not** use `g_ink_session` (hwcshim.cpp:430): it is 1 only while a pen is in contact (vendor commits held), so it misses the app's commits before/after strokes and the settle's tail.
   - *Rule:* `tetra = knob==2 && !g_ink_mode && <settled-pass only>`. Apply in the retetra pass flag and in `ink_settle_step` (`tetra=still` argument, l.3349): with Pen mode the settle boxes go nearest (the black 1029 preview is never colour-converted; the app's own stroke is realised nearest in Fast, so nearest in the settle keeps the stroke identical with no jump on pen lift, which also closes the race in 2.4).
   - *Note:* with knob 2 Pen already avoids tetra on ordinary commits because the app runs in Fast (178: not a quality mode). What the new `g_ink_mode` gate adds is the settled retetra pass and the pen settle. With knob 1 (always) Pen is not excluded unless the same gate is applied.
   - *Caveat to check at implementation:* `ink` is also forced to 0 by `modeCmd` for every non-Pen app, so an app switch Keep -> other app flips the gate at the profile change; fine. A user who sets Fast and draws in Keep gets tetra at settle (nothing to detect); the owner accepted choosing Pen for drawing apps.
3. **Default: `pixel_interp=2` (still-only) ON by default** once the benches (4.2, 4.3) pass, because it adds no latency to interactive commits. Module `post-fs-data.sh` ships 2 after the bench; until then 0. The Quick Settings tile turns it off (on = 2, off = 0); the pref only overrides the module default after the owner touches the tile (2.5).
4. **Tile name: pending.** Task A (QS audit, `work/qs-audit-20261206/`) decides it; keep the placeholder "Color gradients" (class `TilePixelInterp`, subtitle "when still" / "off") until then. Tile label width limit observed on the device: about 5-6 Latin characters in the label row for the 3-column layout before an ellipsis (see the audit).

## 0. Facts that change the picture

1. **The bench never ran the Fast/scroll path.** Every `EINK_UPDATE` in the four bench logs is mode 0xb4 (Regal 180) or 0xb1; no 0xb2. `input swipe` is injected through InputDispatcher, so einkd (which reads `/dev/input`) never sets `vendor.xrz.is_scrolling`; the shim therefore saw ordinary Regal commits (gap ~210 ms, panel-bound), not a finger scroll. A real finger scroll is Fast (178) at a 26.5 ms gap (colour 16.5 ms + ioctl 9.6 ms, bigme-fps-budget). The audit below is therefore about the real scroll too, where the damage is worse.
2. **The measured +36 ms is for ~611 changed rows, not a full frame.** Log stats: `mean rows=608..620` of 1860 per commit (`colour:` lines in blk*.hwcshim.log). So the delta is about **59 us per converted row** (wall, 4 threads) = ~96 ns CPU per pixel (row = 2480 px). Scale: full frame (1860 rows) = **about +110 ms**. Nearest costs 65.7 ms for those 611 rows, but that figure includes the fixed diff/copy of all 1860 rows and HD 256 smoothing (`smooth=1`), so it does not scale the same way. Only the tetra delta is a clean per-row number.
3. **Conversion unit is a whole row.** `inc_rows` (l.1388-1399) / `color_rows` (l.1492) diff a row with `memcmp` and, if any pixel differs, convert all 2480 px. The UI is portrait, the panel landscape (panel x = display y, panel row = display column), so anything that spans the display width touches all 1860 rows (keyboard, full-width banners), while a narrow-in-x change touches few rows.
4. **The tetra code path is wide open:** `conv_lookup` (l.1306) takes tetra whenever `g_use3d && g_pixel_interp_active`, in every mode, because `vivid_fast=1` (module default) keeps the 3D table in Fast/Extreme/A2/DU (`color_select` l.757-762). `con_b6=1` would also keep it 3D with `vivid_fast=0`. Only the 1D path (no 3D stage active) is exempt.
5. **The toggle itself is expensive in the patch.** `refresh_pixel_interp` (l.1685) sets `g_craw_valid=false` and `g_csm_valid=false` on every flip, so the next pass converts all rows again. Fine for a user toggle, fatal for a per-commit decision (see 2.2).

## 1. Slowdown audit

Cost basis: +59 us per converted row (4 threads), +110 ms full frame. "Felt" = my judgement, to be confirmed in the bench.

| # | Situation | Trigger / code | Area processed | Tetra applies (patched) | Cost impact | Felt? |
|---|---|---|---|---|---|---|
| 1 | Finger scroll, Fast 178 (Extreme 179) | einkd sets is_scrolling; vendor commits 178; HWC hook colour pass l.2514-2534 via `color_apply_inc` l.1692 | list pane, ~600 rows/commit (bench-like) | Yes (vivid_fast=1) | colour 16.5 -> ~52 ms, gap 26.5 -> ~62 ms (commits/s about -55 %). Extrapolation, not measured | **Yes, strongly** |
| 2 | Regal/HD scroll without is_scrolling (ADB swipe, mouse, scroll-wheel, apps that animate) | quality mode commits, ~5/s | ~611 rows | Yes | measured: colour 65.7 -> 102.1, gap 210 -> 246, commits about halved | Yes |
| 3 | Page turn / app switch / big image (full frame) | one commit, mode 177/180, `rows`=1860 | 1860 rows | Yes | +110 ms on that commit (panel update itself is 300-700 ms) | Slightly (10-30 % longer turn) |
| 4 | Settled refresh (`gc16_req`, auto N-th page turn, wake) | `gc16_thread` l.2984 -> `recommit` l.2628 -> `color_apply_inc` with `force=false` | normally **0 rows** converted (rows equal `g_craw`); full frame only if tables changed | Only for rows converted now | +0 today. With "retetra" (design) +110 ms before the flash, off the scroll path | No (flash anyway) |
| 5 | Scroll end, `scroll_clean 2` (module default) | `gc16_thread` l.3027-3036 -> `recommit("scroll end", base, base)` | same as 4: rows unchanged unless tables differ | no (rows cached) | +0 today; retetra +110 ms | No |
| 6 | Video / animation per-commit modes | `video` branch l.2444-2453 (YUV layer >= 5 % screen, frame < 600 ms old) rewrites to `video_mode` (179) **before** the colour pass | video rect rows (up to full) per frame | Yes | +20..110 ms per frame; video fps falls roughly in proportion | **Yes** |
| 7 | App transition animations | quality mode, one commit per ~200 ms, mostly full frame | 1860 rows | Yes | +110 ms each: the frame cadence halves | Yes |
| 8 | Nav strip alone (`nav_only`/`nav_split`) | decided l.2416, but the colour pass runs at l.2529 **before** the rewrite l.2555, so the pass still uses the app's mode (and smoothing) | rows of the pressed button, ~100 rows | Yes | +6 ms | No |
| 9 | Keyboard typing / swipe trail (`ime_only`, `ime_split`) | l.2418-2441, 2587-2598; pass before rewrite (as 8) | key highlight + popup, ~150-300 rows (the keyboard spans the display width) | Yes | +9..18 ms per key press on top of ~16 ms | Marginal; swipe trail (A2, commits <150 ms apart) more so |
| 10 | Pen, Pen-mode app, preview ink | `ink_flush`, mode 1029 (DU), black segments drawn by `ink_segment` l.3201 | stroke box | **No**: no colour pass at all | 0 | No |
| 11 | Pen, app-stroke hand-over | `ink_realize` l.3542 -> `color_apply` l.1765 for a box (>= 150 px from the pen), committed Fast 0xb2 dither 3, every 100 ms, **on the ink thread** (same thread as `ink_flush`, l.3690-3691) | e.g. 600x200 px = 0.12 Mpx | Yes | 12 ms on one thread (3 ms if split over 4 workers; `nt=1` when < 32 rows) while preview commits wait | Possibly (pen lag) |
| 12 | Pen settle (pen up >= `ink_idle_ms` 2000) | `ink_settle_step` l.3395 -> `color_apply`, up to 8 boxes of 32 px tiles | 0.05-0.5 Mpx | Yes | +5..50 ms at a moment nobody waits | No |
| 13 | Drawing in an app that is not in Pen mode | normal SF -> HWC commits in the app's Fast/A2 mode | stroke rows (a stroke across the display = all rows) | Yes | like 1/9 | Yes if strokes are long |
| 14 | Status bar clock, caret blink, spinner | small damage, any mode | 20-100 rows | Yes | +1..6 ms | No |
| 15 | Colour table rebuild | `build_tables` l.1146 on any `g_cp_eff` change (gamut/lut_interp/con_b6/cal/oks/tone/vivid, per-app profile, preset, Night) | table build is per colour (64^3, `process_px`); patch does not touch it. After a rebuild `force=true`: full frame converted once | Yes for the one full pass | +110 ms once per change, on top of the build (~130 ms, several x with gamut, pooled l.1177). Two table sets are cached (l.1129), so 177/180 <-> 178 does not rebuild | At app switch only |
| 16 | Wake from sleep picture / first commit after `boot_damage` / composer restart | full pass (`g_craw_valid=false`) | 1860 rows | Yes | +110 ms once | No |
| 17 | Text enhancement (`text>0`, default 0) | `inc_rows` text branch l.1370-1385, `conv_lookup(j->te->f ...)` | changed rows +-1 | Yes | same per-row delta (x ~1.3 for neighbour rows) | Off by default |
| 18 | HD 256 smoothing (`smooth=1`, 177/180 only) | `smooth_strip` l.1628, runs on `g_cproc` after conversion | converted rows | independent | unchanged; but tetra feeds slightly different values into FS, so the dither pattern of re-converted gradient rows changes | No |
| 19 | 1D path (vivid 0, ok_sat 0, no tone/lut/cal/con_b6) | `conv_lookup` else-branch | any | **No** | 0 | No |
| 20 | Dark theme / Night Light / per-app profiles | only change the input pixels and (Night, profiles) the table params | as 3 / 15 | as those rows | no extra per-pixel cost; dark UI is mostly flat (helps the memo, 3.1) | No |
| 21 | Sleep picture, shade/Recents profile rows | `standby_commit`: app pre-renders the raw panel frame, no colour pass. `@shade`/`@recents` rows are E-Ink Control profile switches (props), i.e. case 15 | n/a / full frame at open | n/a / Yes | 0 / +110 ms once per open | Shade open: minor |

Summary of what hurts: cases 1, 2, 6, 7 (anything that commits repeatedly with large damage), then 3, 9, 11. Everything isolated and small is free in practice.

## 2. Design: tetra only when the screen is still

### 2.1 What "still" means (signals the shim already has)

**SUPERSEDED 2026-12-06 (first-commit tetra removed; the gap rule, the `tetra_ok` flag per commit and the row cap below do not apply: commits are always nearest, tetra only in the retetra pass).** Original text: evaluate once per vendor commit in the hook (just before `color_apply_inc` at l.2529), using values already computed there:

```
tetra_ok = knob==2 && g_use3d
        && quality mode: (mod.mode & 0xffff) in {177, 180, 4}      // not 178/179/0x10/0x2 (Fast/Extreme/A2/DU, video rewrites already applied)
        && !scrolling                                               // local from g_scrolling, l.2290
        && !video                                                   // l.2444
        && !nav_only && !nav_split && !ime_only && !ime_split       // computed before the pass, rewrite comes after (l.2555, 2587)
        && !g_ink_session                                           // (vendor commits are held then anyway)
        && now_ms - g_last_commit_ms >= still_gap_ms (default 400)   // atomic, set at the end of every commit incl. recommit/ink
```

- The gap rule is the one that catches animations, app transitions and fast page flipping (cases 2, 7: commits 200-250 ms apart stay nearest) and the first frames of a scroll that start before einkd flags it. It costs nothing new.
- Do **not** use `vendor.xrz.check_commit` (raised 800 ms after any touch/pen/key by einkd): a tap page turn would count as "moving".
- The first 1-2 frames of a finger scroll can still arrive before `is_scrolling` is set (einkd sets it after a >10 px drag) and, after >= 400 ms of quiet, would get tetra: a one-off +36..110 ms on the first frame. Accepted; measure it (4.3). If it is felt, add a short hold-off after a touch-down (einkd can publish it) or the row cap below.
- Optional v2, only if the single-frame latency of case 3 is not acceptable: row cap. Reuse `inc_detect` (l.1352, already used by the text path) as a first phase, count changed rows, and use tetra only if `rows <= still_rows_max` (default 100 % = off; 40 % = +44 ms worst). Adds one extra uncached read pass, so only in the tetra-candidate case, never while scrolling.

### 2.2 Per-row tag, no cache invalidation

Replace the global `g_pixel_interp_active` + invalidate (l.1276, 1685-1691) with:

- `static uint8_t* g_crowtet;` per row, allocated next to `g_cchg` in `cout_prepare` (l.1600-1605): 1 = this row of `g_cproc` was converted with tetra.
- `conv_lookup(in, out, n, bool tetra)`; `IncJob` and `ColorJob` carry `tetra` (immutable during the job, as the patch comment requires). `inc_rows` sets `g_crowtet[y] = tetra` for rows it converts.
- Rows not touched keep whatever they have. A frame is therefore a mix of nearest rows (converted while moving) and tetra rows (converted still / retetra'd). Both come from the same table; the difference is quantisation of at most half a lattice step (see 2.4), so a boundary is not visible, and unchanged rows are not re-driven.
- Reset all tags to 0 whenever `g_craw_valid=false`, on table rebuild (force path), and when the knob goes to 0.
- **Retetra pass.** A flag `retetra` passed to `color_apply_inc` converts every row with `g_crowtet[y]==0` from `g_craw` even if the source row is unchanged (it is the same loop with `need = changed || (retetra && !tag)`; the existing `g_crowseq`/copy logic then hands those rows to the commit buffer, and the smoothing step l.1728-1738 already re-smooths the converted range). Triggered by:
  - `recommit()` with `why` = "settled", "timeout", "scroll end" (covers GC16 settled, auto N-th page turn, `scroll_clean 1` and `2`), when `!g_scrolling` and the knob is 2;
  - a commit whose `mod.mode == 4` (the vendor's own GC16 after a scroll, `scroll_clean 0`), when not scrolling.
  Not for "keyboard pause" / "after the swipe" (partial areas; they re-send rows that are already current).
- **Interruptible**: `recommit` holds `g_commit_lock` while it runs the pass (l.2629-2693), so a +110 ms retetra would block the HWC thread if a touch starts at that moment. Run the retetra in bands of ~200 rows, releasing `MapGuard` between bands and bailing out when the HWC thread announces a commit (an atomic `g_commit_waiting`). Unfinished rows stay tag 0 (nearest), which is exactly today's picture.

### 2.3 When tetra runs / when nearest

| Case | Pass | Result |
|---|---|---|
| Finger scroll (178/179), video, animation, fast page flips (gap < 400 ms), keyboard, nav strip, pen realize | normal | nearest (today's speed) |
| Single commit after >= 400 ms quiet in 177/180, any size | normal | tetra for the rows converted (page turn, app open, small taps, text editing pauses) **SUPERSEDED 2026-12-06: nearest; page turns get no tetra on the commit, only the settled retetra pass** |
| Scroll end, settled GC16, wake, N-th page turn | retetra | rows still nearest are re-converted before the commit; the flash/redraw that happens anyway carries them. **No extra panel update is added.** |
| Pen up (settle), after 2 s idle | `color_apply` boxes | tetra (a pass with `tetra=still` argument; `ink_realize` passes false); **2026-12-06: nearest when Pen mode is in force (`g_ink_mode`)** |
| Knob toggled in the tile | tag reset + `gc16_req` bump (same as colour-knob changes, `Eink.clearScreen`) | one settled retetra pass shows the new look |

Why not an idle "upgrade" update (convert nearest rows with tetra after N seconds, re-send them): it is an extra panel update whose only content is a +-1 level dither change; on e-ink that is a visible shimmer for little gain. Offered as an optional knob value 3 for the owner to try, not recommended.

### 2.4 Pen-lift colour jump

- Black preview ink (1029/DU) never goes through the colour table, so lifting the pen cannot change it by tetra.
- The app's own stroke is handed over in Fast with nearest (`ink_realize`, case 11), then **the settle already re-commits those tiles through the colour pass in the held vendor mode** (`ink_settle_step` l.3395-3425, tiles = SF raw differs from the copy taken at pen-in, plus tiles our commits touched). With tetra only in the settle, nothing extra is sent; the pixels in that commit are the ones that would have been sent anyway.
- Magnitude: lattice step is 255/63 = 4.05 input levels, so nearest vs tetra differ by up to ~2 input levels, ~2-6 output levels after the curve slope, i.e. < 0.4 of one panel level (17 per level). Flat strokes in a palette colour will not visibly change; only gradient fills can shift by a dither pattern. To be confirmed with the host reference (`ink-color-lab/test_math.py` samples 120k colours): report max and p99 |nearest - tetra| of the built table.
- Settled GC16 / scroll_clean 1: the flash hides it. scroll_clean 2 (no flash, module default): the re-sent frame differs from the panel in at most those <= 1-level dither changes in gradient regions, i.e. the "settle" the owner already accepts after a scroll; text and flat UI are table nodes (0/255 exact, greys within 2) and do not move.
- Race to watch: `ink_settle_start` stamps `g_last_commit_ms`, so an `ink_replay_held("end")` frame right after it falls under the 400 ms gap rule and is converted nearest, over a tetra settle. Rare (needs a frame drawn while the boxes went out); include in the pen test.

### 2.5 Knob design

`vendor.debug.hwc.shim.pixel_interp`:

| Value | Meaning |
|---|---|
| 0 | nearest everywhere (current default in the patch; today's production behaviour) |
| 1 | tetra always (kept for A/B and the Color Lab; the slow mode) |
| **2** | **still-only (new, proposed default)** |
| 3 | optional: 2 + idle upgrade update (experimental) |

Secondary knobs (read in `refresh_knobs`, l.640-700): `pixel_interp_gap_ms` (400), `pixel_interp_rows` (100 = no cap). Log: replace the one-shot `colour-lab pixel_interp=` line (l.1749-1757) by a per-60-commit counter in the `perf` line: `tetra rows / nearest rows / retetra rows`.

Default and persistence (same pattern as `scroll_clean`, `smooth`, `con_b6`):
- Module `post-fs-data.sh`: `sp vendor.debug.hwc.shim.pixel_interp 2` next to `con_b6` (l.33). Set before the composer starts, so no composer-restart issue.
- E-Ink Control pref `pixel_interp` (boolean). `Eink.applyAll` (l.367) re-applies it at boot/app start **only if the pref exists** (`applyScrollClean` pattern, l.362), so the module default stands until the owner touches the tile; afterwards his choice survives module updates.
- It is a global image-quality setting, not per app (not in `Profiles`; per-app would also multiply table/tag resets).
- (2026-12-06: default 2 confirmed by the owner once the bench passes.) Ship default **2** only after the bench (4.2) shows the scroll cadence unchanged; until then ship the code with default 0 in `post-fs-data.sh`.

Interaction with other stages: all of them act at table-build time (`build_tables` l.1146; cal replaces the stages in `process_px` l.1079, lut/lut_interp l.1123, gamut l.1111, con_b6 l.1082), and the tetra pass only samples the finished 64^3 table, so it composes with every one of them and with the cached table sets. Fast modes keep the table without sat/ok/tone/cal/gamut/lint unless `vivid_fast=1`; with `vivid_fast=1` the Fast table is the quality table but is never read with tetra (rule above). `smooth` (FS dither) and `text` run after/around the lookup and are unaffected. Per-app profiles change `g_cp_want` -> rebuild + force: that frame is a full pass and follows the rule (app switch is a still commit -> tetra, +110 ms once).

### 2.6 Quick Settings toggle

Placement: **a new tile in E-Ink Control (org.b1051c.einkctl)**, not the existing ones. "Color" (`TileColour`) is the preset chooser, "Color boost" a stepped chooser, "Smooth"-named things are taken by the HD 256 `smooth` knob, so the label must not say "smooth". Proposal: class `TilePixelInterp` (like `TileAntiShake`/`TileTurbo`: on/off, `TOGGLEABLE_TILE`), label "Color gradients", subtitle "when still" (on, state ACTIVE) / "off" (INACTIVE). US spelling, no "colour" in any string.
- Pref `pixel_interp` boolean; on = prop 2, off = prop 0. `Eink.applyPixelInterp(c)`: `Root.async("setprop vendor.debug.hwc.shim.pixel_interp " + v)` (the same `Root.async` su path as `applyTurbo`/`applyScrollClean`), then `Eink.clearScreen(c)`'s `gc16_req` bump so the next settled pass shows the new look. Called from `applyAll`.
- Also a switch row in the main screen Color tab (`TabColor`) for the same pref (the app has a matching control for each tile, e.g. Scroll refresh in `TabMotion`), using the card UI (`Ui.java`, feedback-card-ui-style).
- Needs: `<service android:name=".TilePixelInterp" ... QS_TILE + TOGGLEABLE_TILE>` in AndroidManifest, `tile_pixelinterp` string, `ic_tile_pixelinterp.xml` vector.
- **Set-tiles trap:** a new tile is not in the user's QS list. `settings put secure sysui_qs_tiles` is reverted on A16; read the current list, append `custom(org.b1051c.einkctl/.TilePixelInterp)` and apply with `cmd statusbar set-tiles` (recipe in `scroll-refresh-tile.md`). For clean installs add it to the ROM default QS layout (`rom/defaults/system/apply-system-defaults.sh` ~l.442-456, `ROM-DEFAULTS.md` row). Owner's current layout must be preserved (set-tiles replaces the whole list).
- Versions to bump: **eink-compat 0.1.60 -> 0.1.61** (versionCode 61 -> 62; shim change + `post-fs-data.sh` default; `module.prop`, update JSON `rom/updates/b1051c-eink-compat.json`, `rom/payload.json` entries l.65-66 `modules/10-b1051c-eink-compat-v0.1.61.zip`); **E-Ink Control 0.16.0 (vc79) -> 0.16.1 (vc80)** (`rom/payload.json` l.102-103 apk name); einkui unchanged (0.4.11). Zip only after the owner's OK; publishing needs his explicit approval (safety rules).

## 3. Optional: making the tetra loop cheaper (independent of the toggle)

The measured 96 ns CPU per pixel is ~250 cycles: far above what the algorithm needs, so there is headroom before any SIMD.

3.1 **Scalar fixes (likely 2-4x, cheapest first)**
- Flat-run memo in `conv_lookup`: `if (p == prev) { out[i] = prev_out; continue; }`. E-ink UI (white backgrounds, dark theme, text lines) is mostly runs of equal pixels; applies to the nearest path too. Estimated 3-6x on typical UI content, ~1x on photos.
- Node fast path: all three fractions 0 (after the 63/255 scaling, 0 and 255 inputs, i.e. white and black) -> `table[base]`.
- Rewrite `pixel_tetra_lookup` without the `frac[]`/`step[]` arrays and lambda (they spill to the stack and the swaps are data-dependent branches): compute the 6-way ordering from three compares and select offsets with conditional moves; use the table as `uint32_t` with the four corner values loaded once, then blend with 16-bit math: `(v*w + 127)/255` -> `(x + 128 + ((x+128)>>8)) >> 8`.
- `v / 255u` for `v = value*63`: constant division; compilers turn it into mul+shift, but verify in the generated code (`-O2 -S`).

3.2 **NEON** (aarch64, MT6877: 2x A78 + 6x A55): the four corner loads are scalar gathers from a 1 MiB table (L2 resident, independent, so the OoO core overlaps them); NEON helps the arithmetic only. Per pixel: build the four corner words, treat each as 4 bytes, `vmull_u8`/`vmlal_u8` with the four weights (duplicated per byte lane), rounding via `vrshrn`/`vqrshrn`; process two pixels per q-register. The ordering network can be done 4 pixels at a time with `vmin/vmax` and `vbsl`, but producing the table offsets from it needs lane extraction. Estimate: 3-4x on the arithmetic, 1.5-2x overall because of the loads, so +36 ms -> about +18..24 ms for 611 rows; with 3.1's memo on UI content likely under +10 ms. Medium effort, needs a host test against the scalar reference (`test_math.py` style) and bit-exactness (the scalar rounding is the spec).
3.3 **Cheaper area**: convert only the differing x-span of a changed row (first/last differing pixel by `memcmp` from both ends) instead of the whole 2480 px. The keyboard band (display width = all rows, 28 % of each row) and nav strip would drop 3.5-7x, for nearest and tetra alike. The commit-buffer copy (`copy rows`, l.1383/1398) stays row-wide.
3.4 **GPU port: not worth it.** In Fast the whole gap is colour 16.5 + ioctl 9.6 ms; in Regal (bench) colour 66-102 ms + ioctl ~23 ms of a ~210-246 ms gap, so ~120 ms is neither colour nor ioctl (SF render, fences, vendor `processImage`, panel-bound pacing) and a GPU would not touch it. The composer HAL has no GL/Vulkan context; adding one means a second Mali client next to SF, on a device with a known Mali wedge (phh backpressure workarounds in `post-fs-data.sh`), plus dmabuf import and fences with 2-5 ms of latency per submit, and FS smoothing (sequential per strip) stays on the CPU. A 3D texture would give trilinear, not tetra, unless emulated with four fetches. Verdict: no. Spend the effort on 3.1/3.3.

## 4. Test plan

### 4.1 Preparation (device writes need the owner's OK; shim swap is not a partition write)
- Build the new shim on the host from `work/shim/hwcshim.cpp` + still-only change (`work/shim/build.sh`, NDK 26.3, `ANDROID_NDK_HOME`); note md5 of the live 0.1.60 shim (stripped sha 11b911a5...) and keep the backup copy.

> **SUPERSEDED 2026-12-06:** do not swap the shim in place (breaks panel GC16 refresh until reboot). Install via `magisk --install-module <zip>` + reboot.

- `perf` needs to be set **before the composer starts** (hooks install then): `setprop vendor.debug.hwc.shim.perf 1` then the in-place swap: `ctl.stop vendor.hwcomposer-2-3`; `cat new > <module file>` (same inode and label); `ctl.start vendor.hwcomposer-2-3`; `ctl.restart surfaceflinger` by hand. Trap: afterwards the tablet is Dozing and locked ~20 s later: `input keyevent WAKEUP` + `wm dismiss-keyguard` (owner unlocks before any browser test).
- Rollback = the same swap with the saved 0.1.60 file, or `setprop vendor.debug.hwc.shim.pixel_interp 0` (live, no restart).

### 4.2 Automated bench (ABAB)
Blocks A=0, B=1 (always), C=2 (still-only), order ABCABC..., same load, each block 40 s, as the Color Lab (`.stats`: wall, composer CPU, SF CPU, plus the shim `perf1` lines: `gap=`, `color=`, commit count).
1. **Real scroll** (this is the missing case): drive the touchscreen through raw evdev (wave-4 method: 24-byte `input_event` writes to `/dev/input/event5`, test drags `/data/local/tmp/{drag,dragup}`; logical x = 1859 - rawY, y = rawX; Settings list pane at x=1500 in the Hebrew build, not 300). Verify `vendor.xrz.is_scrolling` flips and the log shows 0xb2 commits; `input swipe` does not exercise this path.
2. Same drags with `input swipe` (reproduces the Color Lab Regal numbers, case 2).
3. Acceptance: C within 1 ms of A in Fast gap and commits/s; case 2 within ~5 %; counters show tetra rows ~0 during the drag and a retetra pass after it.
4. Page turn (KOReader 0-damage and full page; Gallery image): per-commit `color=` with `perf=2` (distorts CPU, use for latency only). Expect +36..110 ms on the single frame for C.
5. Settled pass: scroll, stop, wait 1.5 s; log must show `full refresh (scroll end)` with `rows=` of the retetra pass; time to the commit; then `screencap` vs the frame after a `gc16_req` bump must be identical (no stale rows).
6. Keyboard typing script (`input text` types in one burst; use per-key `input keyevent`), and a swipe trail via evdev drag over the keyboard rect: no tetra rows, colour pass unchanged.
7. Video (Gallery clip): fps and `video playing` log; tetra rows 0.
8. Knob flips A->C->A at runtime: no full-frame invalidation cost per commit (rows counter).

### 4.3 Pen simulation (no stylus needed)
The Wacom digitizer is an evdev device read by einkd; writing `input_event` structs to its node as root (wave-4 `/data/local/tmp/pen`, same 24-byte format; fields ABS_X 0..2480, ABS_Y 0..1860, ABS_PRESSURE 0..4095, BTN_TOOL_PEN, BTN_TOUCH, SYN_REPORT) is a real pen for einkd and the shim. `ADB input stylus swipe` goes through InputDispatcher only: it exercises the non-Pen-mode path (case 13), not the ink layer. Needs `vendor.debug.hwc.shim.ink 1` (E-Ink Control sets it for a Pen-mode app; or set by hand) and `persist.b1051c.pen_palm` irrelevant to injection. Scenarios: (a) write a word in a Pen-mode app, lift, wait 3 s: log line `pen session settled: ... settle N boxes / px` and that `ink_realize` boxes used nearest, the settle used tetra; compare `screencap` of the canvas before/after the settle (diff in the stroke tiles: expected < 1 panel level); (b) long strokes while measuring `ink commits avg/max us` with A vs C (must be equal); (c) a stroke immediately followed by a new pen contact (settle interrupted: no stale tiles).

### 4.4 Visual owner test (blind, as before)
Color Lab's A/B card (`ink_color_check.py --require-interp`) with the new knob value 2: (1) still gradients: pastel ramps, greys, a photo; owner should see the tetra look (the thing he preferred) after the settle; (2) scrolling a photo-heavy page: no new stutter vs today; (3) the moment of the settle (scroll_clean 2, no flash): any visible shimmer in gradients? (4) write with a colored pen in his drawing app and lift: any colour change in the stroke?

### 4.5 Open questions for the owner
1. Which drawing/handwriting app do you use (is it a Pen-mode app with the ink layer, or a normal app)? Which pen colors and fills (flat vs gradient brushes)?
2. Is a +36..110 ms longer single page turn / app open acceptable for tetra, or do you want the row cap (tetra only for small changes) with the settled pass doing the rest?
3. After a fast page flip (gap < 400 ms) the page you stop on stays nearest until the next full refresh; acceptable, or do you want the optional idle upgrade (value 3, one extra subtle update)?
4. Tile label: "Color gradients" OK? On/off only, with "always" (value 1) kept as a developer value?
5. Ship default: still-only on (2) as soon as the bench passes, or off until you turn the tile on?
6. Is a short first-frame hitch at scroll start acceptable if einkd's flag arrives late (4.2 will measure it)?
