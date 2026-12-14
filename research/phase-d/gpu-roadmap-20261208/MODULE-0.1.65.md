# Module eink-compat 0.1.65 (vc66): 0.1.64 + CPU mask dither (smooth 2) as the boot default + blue-cusp gamut fix (gamut_scan)

Built 2026-12-08 on the host. Nothing installed, pushed, committed or published; adb not used; `work/rom/payload.json`, `work/rom/updates/`, `docs/`, `work/module/b1051c-eink-compat/` (the 0.1.64 mirror), lab sources and all existing release files untouched. Never run on the tablet.

## What changed vs 0.1.64

- Shim: the CFA-aware blue-noise mask dither of lab10 (`smooth` 2) and nothing else. Ported pieces: knob parse (`smooth` > 2 = 1), `smooth_mode()` returns the kind 0/1/2, `color_apply_inc(int smooth)`, mask `kMask255` (inlined in the source, sha of the 65,025 bytes `62810892...c125`, equals `bn255cfa_a4.r8`), scalar `dither_row_scalar` + NEON `dither_row` (always NEON on arm64; the `opt` knob does not exist), `DitherJob` on the existing worker pool (16-row dynamic chunks), kind comparison in the mode-flip logic (any change restamps all rows, soft), no `g_csm` / `g_csm_in` for kind 2, callers use `int smooth`.
- Second change (added later the same day, "Fix A"): `gamut_scan` knob, see the section below. Everything in this section up to "Artifacts" describes the first change; the smooth-2 verification numbers below were produced before Fix A and re-run after it (same results).
- Not ported: all GPU code, `gpu_*`, `pace_ms`, `fcp_skip`, `opt`, `perf1` `sm=`/`sm_us=` fields (0.1.64 has no per-pass perf struct to extend; adding one would be new instrumentation).
- Shim default when the prop is unset stays `smooth` 0 -> 0.1.64 code path (byte-identical, see below); the module sets the prop.
- Module: `post-fs-data.sh` line `smooth 1` -> `smooth 2` (+ 2 comment lines); everything else identical to 0.1.64 (scroll_wait_ms 0, ct_snap 1; there is no `opt` prop in 0.1.64). `module.prop`: version 0.1.65, versionCode 66, one sentence appended to the description, updateJson unchanged. Zip: same 17 entries, order, modes, compression as 0.1.64 (built by copying the 0.1.64 zip entry by entry, replacing only `module.prop`, `post-fs-data.sh`, the shim).
- versionCode: 0.1.64 = 65. Lab zips on disk: lab5..8 / gpushadow* / perfrows = 62, lab9 = 63, lab10 = 64, 0.1.63 and 0.1.63-opt1 = 64. 66 is above all of them (the tablet currently reports 64 for lab10); no collision.

## Artifacts (final, with Fix A)

| Artifact | Path | sha256 |
|---|---|---|
| Release source | `work/shim/release/hwcshim-0.1.65.cpp` | `4c032604a22199dfd122d14441bf857dd3cbaa4dd2165c03fc334bd7136787fa` |
| Shim, stripped (544,896 B) | `work/shim/out/0.1.65/hwcomposer.mtk_common.stripped.so` | `5597346a77e924c3404c7602ade82a422278b6eff59e09fb5fecfa49c9f7d30d` |
| Shim, unstripped (922,648 B) | `work/shim/out/0.1.65/hwcomposer.mtk_common.so` | `748debe67d7ec16b883e608f6b2b0d9f09d19188e320a2dc954e097d9d9670d5` |
| Module zip (180,599 B) | `work/module/b1051c-eink-compat-v0.1.65.zip` | `8707bf6b6b2978ef17917ddac35ac17b7c3ba978eae53decf8009779c67007ee` |

Before Fix A (smooth-2 only), kept under distinct names, same version string 0.1.65 inside:

| Artifact | Path | sha256 |
|---|---|---|
| Source | `work/shim/release/hwcshim-0.1.65-pre-gamutfix.cpp` | `160d06316226a7b4caa190cb062bcce93381e66ac81aec710385945614df8090` |
| Stripped / unstripped .so | `work/shim/out/0.1.65-pre-gamutfix/` | `454ba71c...5895d53` / `85e76b1a...6c645` |
| Zip | `work/module/test/b1051c-eink-compat-v0.1.65-pre-gamutfix.zip` | `aea3313436e0ed50cb4985ac6ad99f6adeb7f9f6300f5281db8a2bc3175d8179` |

The final zip differs from the pre-gamutfix zip only in `module.prop` (one more description sentence) and the shim .so.

Build: `work/shim/build.sh` (NDK 26.3, same flags) on a scratch copy with the source as `hwcshim.cpp`, `OUT=work/shim/out/0.1.65`; 0 warnings. The same procedure on `hwcshim-0.1.64.cpp` rebuilds the 0.1.64 stripped .so byte-identical (`1c688c20...`). `check_no_lut.py` with the `lut/` windows: 82 windows, none found. DT_NEEDED liblog, libdl, libm, libc; HMI exported; `unzip -t` clean. The size grew by the mask (65 KB).

## Host verification (Mac; `host-0.1.65/` here, reused harness `h164` / `bench164`, extended with an `SMK` env for smooth kinds)

a. smooth 0/1, 0.1.64 vs 0.1.65: `bench_eq equiv 300 40` + `equiv 30 250` = 19,500 commits, 0 differences (commit buffers, `g_craw`, `g_cproc`, `g_csm`, `g_csm_in`, row stamps/tags, scalar state; random threads 1..8, ct_snap, pixel_interp 0..2, text, retry scripts, all modes). Output in `equiv_results.txt`.

b. smooth 2:
- vs lab10 block (GPU code is outside the colour block; GPU knobs have no effect there), `SMK=1` (random kinds 0/1/2, mid-sequence kind flips): 12,000 + 7,500 commits; `SMK=2` (mostly 2): 6,000; plain 0/1: 6,000. 31,500 commits, 0 differences, same state compared as in (a).
- vs the Python reference (`host_dither_check.py`, output `check_result.txt`): 101 commits (kind 2: 54, kind 0 untouched: 35, kind 1 level-set only: 12), full 2480x1860 buffer compared per commit, 0 FAILED. Includes mask-wrap rows 254/255/509, mode flips, kind flips 2->1->2->0->2.
- NEON vs scalar row: 69,870 rows, 0 mismatches (`rowtest_result.txt`).
- The mask inlined in the 0.1.65 source equals `work/shim/lab10/bn255cfa_a4.r8` byte for byte.

c. Mac timings (median, 4 threads, full-frame mode 180): total smooth 1 5.5 ms -> smooth 2 1.3 ms; smooth stage 4.7 -> 0.4 ms (about 11x); 1 thread: stage 12.1 -> 1.2 ms. Shade stage 2.8 -> 0.3, scroll 1.6 -> 0.2. Relative only (`check_result.txt`).

## Fix A: blue-cusp fix in the gamut stage (knob `gamut_scan`)

What: `gamut_cmax` (OKLCh chroma limit of the G4 stage) found the largest chroma inside the sRGB cube by bisection from [0, 0.4]; at the blue cusp the ray leaves and re-enters the cube, and the bisection could end on the wrong crossing (source comment: "up to 120 LSB"). At the live settings the baked 64^3 table had a spike on the blue axis: inputs (0,0,181..186) gave B 144 instead of 255. New search (`gamut_scan` 1): walk the ray in 160 steps (0.4/160) for the first exit from the cube, then refine inside that bracket with the same Illinois closing as before. Prototype and diagnosis: scratch `blue/h2` (read only, taken as is).

Knob: `vendor.debug.hwc.shim.gamut_scan`, 1 = first-exit search (default when the prop is unset), 0 = the old bisection (same code path as 0.1.64, bit-identical). Read in `refresh_knobs` with the other table knobs; it is a field `gscan` of `ColorParams`, so it is part of the table key (`g_cp_eff` vs `g_cp_built` memcmp and the two cached table sets): flipping it at runtime rebuilds the table (the next commit bakes it, as for `gamut` / `ok_sat`). In `color_select` it is forced to 0 when `gamut` or `ok_sat` is 0 (fast modes without vivid_fast), so no rebuild happens for nothing. The "colour tables:" log line shows `gamut_scan=`. `post-fs-data.sh` does not set it.

Host verification (tabtool = the real 0.1.65 block; `gamutscan_check.py`, output `gamutscan_result.txt`):
- (a) gamut_scan 0, smooth 0/1: byte-identical to 0.1.64 over 19,500 commits (300x40 + 30x250), 0 differences (`equiv_results_gamutfix.txt`). The smooth-2 comparisons against lab10 were re-run with the new source (SMK=1: 19,500 commits, SMK=2: 6,000), 0 differences; the Python-reference check (101 commits) and NEON-vs-scalar (69,870 rows) re-run: 0 failures.
- (b) live settings (sat 86, contrast 30, brightness 0, mode 4, ok_sat 60, ok_neutral 20, gamut 1, lut_interp 1, con_b6 1): 1276 of 262,144 nodes change (confirms the scratch count); max change 121 LSB, mean 51.4 LSB over the changed nodes (max channel). Lattice-index ranges of all changed nodes r 0..52, g 0..45, b 5..62; the 1100 nodes that change by 10 or more lie in r 0..28, g 0..29, b 14..61 (the scratch figure r,g <= 29, b 14-61); the other 176 are changes under 10 LSB reaching further out (in 8-bit input units up to r 210, g 182).
- (c) blue axis (0,0,b), b = 0..255, nearest and tetra: monotone non-decreasing in B for all 27 settings (contrast 0,10,16,20,22,30,40,42,50 x brightness 0,10,25, sat 86, rest as live) with gamut_scan 1. With gamut_scan 0, 8 of the 27 are not monotone, in both nearest and tetra: (con, bri) = (30,0), (30,25), (16,0), (20,0), (22,0), (22,25), (42,0), (50,25).
- (d) 50/50/50 (sat 50, contrast 50, brightness 50, mode 4): 162 nodes change, max 108 LSB.
- (e) bake time on the Mac, 4 threads, median of 5 full rebakes: live 25.5 ms -> 40.7 ms (x1.60); 50/50/50 25.8 -> 42.8 ms (x1.66). The bake runs on a knob change only (commit thread); the device ratio was not measured and may differ.

Fixes: a dark band in dark-blue gradients at some contrast / brightness settings. Does not fix: a slight dip next to pure blue that comes from the stock LUT itself (not from the gamut stage). Not checked: the effect on real images or on the panel (never run on the device); other hues were not compared beyond the 1276 / 162 changed nodes listed above.

## Unverified

- This build has never run on the tablet (nor has the gamut_scan search; the table change is verified on the host only). smooth 2 itself ran on the tablet only in the lab10 build (owner A/B tonight); the release build differs from lab10 by removed code and an inlined mask, equal on the host.
- Clean install of the zip, boot with smooth 2, a switch smooth 2 -> 1 at runtime on the device, composer CPU / battery: not tested.
- Zip not in `payload.json`, not published.

## Who writes the `smooth` prop

Searched `work/app/*` (einkctl, einkui, sleep, overlays), `work/einkd`, `work/sysui`, the module scripts and `tools/`: the only writer of `vendor.debug.hwc.shim.smooth` is `post-fs-data.sh` (`sp ... smooth`, `resetprop -n`, every boot, before the HALs start). `service.sh` and `customize.sh` do not touch it. The E-Ink Control source (einkctl, Eink.java / Profiles.java / the tiles) has no `smooth` write: its "Smooth" tile is `scroll_wait_ms`, unrelated. No generic "write all knobs" path was found (no prop name built from a variable). Only lab tooling (`tools/ink-color-lab/ink_color_check.py`) lists `smooth` as a knob to set from the host. So a boot default of 2 survives at runtime, and no app writes 0/1 over it. Caveat: this reads the sources on disk; an installed APK or another module that is not in the tree could differ (not checked, no adb). Effect for the owner: a manual `setprop ...smooth 1` lasts until the next boot.

## Rollback

Install `work/module/b1051c-eink-compat-v0.1.64.zip` (sha256 `10de17dbbbdd87f69415ca54c51323a71735e55ac018e46606185c0e8a3001c5`, shim `1c688c20...`) and reboot (no in-place shim swap). Quick fallbacks without a rollback (as root; I expect the shim to pick them up per commit via `refresh_knobs` but did not run it): `setprop vendor.debug.hwc.shim.gamut_scan 0` (old bisection, table rebuilt) and `setprop vendor.debug.hwc.shim.smooth 1` (Floyd-Steinberg). Intermediate step: the pre-gamutfix zip (smooth 2 only).
