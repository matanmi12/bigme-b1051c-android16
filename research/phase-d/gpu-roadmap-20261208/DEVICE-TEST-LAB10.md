# Device test plan, lab10 (for when the tablet is back). Nothing here has run.

Extends `DEVICE-TEST-LAB9.md` (lab9's tests T0-T9 stay as written; this file references them and does not repeat the cell scripts, arming recipe or abort list).
Package: `work/module/test/b1051c-eink-compat-v0.1.61-lab10.zip` (module.prop 0.1.61-lab10; shim = `work/shim/out/lab10/hwcomposer.mtk_common.stripped.so`, sha256 5c55a324...ae71). Install through the Magisk app (owner), reboot once. Boot defaults: production `smooth 1`, `scroll_wait_ms 0`, `ct_snap 1`, `opt 1`, no gpu knob.
Rules as in lab9: perf 2 only during measuring cells; every knob set by hand from a root shell; `gpu_var` before `gpu 2`; `setprop vendor.debug.hwc.shim.gpu 0` is the abort (live leaves cleanly), reboot if the panel or composer misbehaves; never refresh mode 183; never start `gpu 2` from post-fs-data. Reset after each cell: `gpu 0`, `perf 0`, `smooth 1`, `gpu_post 0`, `gpu_modes 0`.
Notation: `P=vendor.debug.hwc.shim`.

## L0 Sanity (5 minutes, no GPU)
1. Boot, `getprop | grep hwc.shim`: scroll_wait_ms 0, ct_snap 1, opt 1, smooth 1. logcat: lab10 shim loaded, no W/E.
2. lab9's T0.2 control cell (CPU, defaults, smooth 1) still gives the lab9 numbers: lab10 with the new knobs off must behave as lab9.
3. `setprop $P.perf 2`, turn a page in KOReader (Regal 180): the `perf1` line now ends with `sm=1 sm_us=NNNN`. Expect `sm_us` of tens of ms on a full-frame commit (FS). Then `setprop $P.perf 0`.

## L1 The look: smooth 1 (Floyd-Steinberg) vs smooth 2 (CPU mask dither). CPU only, no GPU involved
Purpose: the owner decides by eye whether the mask dither is acceptable or better. Coordinator toggles, owner does not know which is which for the first pass (3 passes, scored, then one open comparison).
How to switch and show it: `setprop $P.smooth 2` (or 1). The next commit after the change rewrites the whole frame (restamp + one full-frame pass), so trigger a full redraw: turn the page / change screens, or request a settled full refresh (`setprop $P.gc16_req <last+1>`: the helper re-sends the frame as a GC16 through the colour pass with the app's mode, smoothed). Always compare like with like: same screen, same light (front light 0 and 30 %), same distance.
Screens and gestures (all in HD 177 or Regal 180; check `perf1 mode=` once if unsure):
1. Gradients: a full-screen grey ramp and a colour ramp (any image viewer, or a test PNG in KOReader / Gallery): look for banding, grain size, visible repeat / pattern (the mask repeats every 255 px), diagonal structure, colour cast on greys.
2. Cream and gray flats: the cream F7F4E7 wallpaper / page background, a mid-grey flat (#808080), a light grey flat (#E0E0E0): grain visibility at reading distance, any coloured speckle (mask uses one threshold for R, G, B, so it should be luminance grain only).
3. UI: Settings list, the notification shade, the launcher: icons with soft shading, toggles, thin lines: edges, haze.
4. Text: a KOReader page of dense text (serif and sans), and a web page in the browser: sharpness, noise around glyphs, thin strokes breaking up.
5. Photos: one portrait (skin), one landscape (sky gradient, foliage), one colour-saturated image.
6. After a PAGE TURN (180 settle) and after a SCROLL END (scroll_clean 2: the frame is shown again in the app's mode, dithered): does the settled frame look the same as the frame during the scroll (scroll frames are NOT shim-dithered in either setting: Fast 178 with the kernel dither, so a difference between the scroll frame and the settled frame is expected and is the same in both settings; note only whether smooth 2 makes the transition calmer or louder).
7. Stability: stare at an unchanged region while something else on the screen changes (typing, a clock): FS keeps unchanged pixels (no crawl); smooth 2 is stateless but its output for unchanged pixels is identical by construction. Report any shimmer.
Score per screen: A better / B better / same, plus one word (grain, banding, pattern, cast). Decision rule: smooth 2 is a candidate if it is "same" or better on screens 2, 3, 4 and not worse than "slightly" on 1 and 5; a coloured speckle on grey (screen 2) is a FAIL for the current mask anchor (risk 2 in LAB10.md).

## L2 CPU timing of Regal / HD commits: smooth 1 vs smooth 2
Cells (same as lab9 cell scripts, 3 repeats each, `perf 2`, `gpu 0`): (a) shade pull-down and release (1100-row changes), (b) app switch via Recents (full frame), (c) KOReader page turn (full frame, Regal 180), (d) typing in a text field (40 rows), and (e) the first commit after flipping `smooth` (the one-time full-frame cost).
Read from the `perf1` lines of mode 0xb4 (180) / 0xb1 (177): `color=` (the whole colour stage), `sm_us=` (FS pass + copy vs dither pass + copy), `ts_conv_us=`, `ts_scan_us=`, `commit=`, `ioctl=`, and from the `perf n=60` window `smooth_us=mean/max`.
Expected (ESTIMATES from the Mac numbers x 17.6, see LAB10.md section 5; device FS was observed at 60-72 ms):
| cell | smooth 1 | smooth 2 expected |
|---|---|---|
| full frame (b, c) `sm_us` | 56-72 ms | 6-10 ms |
| full frame `color=` | 70-90 ms | 18-28 ms |
| full frame `commit=` | 86-96 ms | 25-40 ms |
| shade (a) `sm_us` | 35-45 ms | 4-6 ms |
| typing (d) `sm_us` | 2-4 ms | < 1 ms |
| (e) first commit after the flip | one full FS pass | one full dither pass (about the full-frame row) |
PASS: full-frame `sm_us` (smooth 2) <= 0.25 x smooth 1 and full-frame `commit=` <= 45 ms; nothing else regresses (scroll cell, Fast commits unchanged: run lab9's T0.2 again with `smooth 2`: 0xb2 numbers must not change, since 178 never gets a dither). FAIL / investigate: `sm_us` of smooth 2 above 25 ms (then the loop is memory-bound or the pool is starved: repeat with `color_threads 8` and 2), or any visible band boundary at a row-chunk edge (every 16 rows) in the flat test of L1.
Also record composer CPU (`/proc/<pid>/stat` utime+stime over the cell, as `gl_win.sh` does) for both settings.

## L3 GPU live with the dither (Regal / HD), `gpu_post 2` + `gpu_modes 1`
Only after L1 says smooth 2 is acceptable and L2 passed.
Arming (lab9's recipe, T2.1): a static screen that is in HD / Regal (KOReader open on a page, nothing moving). Set in this order:
`setprop $P.smooth 2; setprop $P.gpu_modes 1; setprop $P.gpu_post 2; setprop $P.gpu_var 0; setprop $P.gpu_verify 8; setprop $P.gpu_snap 0; setprop $P.gpu 2`, wait 3 s, then do the gestures. Arming itself (3 validated self-tests) needs qualifying commits: turn a page, then draw a short slow scroll in Settings (Fast commits arm the plain self-test, lab9 T2.1/T2.2 apply unchanged).
Expected log sequence (logcat `hwcshim`):
1. `gpu live: ARMED after 3 validated self-tests ...` (as lab9).
2. The first 177 / 180 commit after that: `perf1-live path=cpu-fallback(arming)` (reason `arming` = it went through the CPU, correct), then `gpu live: selftest(dither) #1 var=0 rows=64 ... exact_diff_vs_cpu_nearest=0` and `gpu live: dither self-test passed (bit-exact on 64 rows)`.
3. Following Regal / HD page turns: `perf1-live path=gpu-live ... post=2 dith=1 var=0`, preceded by `verify(dither) #1 ... #8` with `exact_diff_vs_cpu_nearest=0`.
PASS (correctness, hard): the dither self-test passed, verify(dither) #1..#8 all exact (diff 0, var 0), no DEAD, no `kernel-reject`, no `DITHER self-test mismatch`, no `fused dither failed`. FAIL: any of those lines: record the printed first pixel (cpu / gpu words), then `gpu 0`, stop the cell, do NOT retry with another variant before looking at the log. A self-test mismatch only turns the dither off (the CPU keeps smooth 2); a driver fault would take the composer down: reboot, keep `logcat -b crash` and `dmesg`.
Look: on the same static screen toggle `gpu 0` / `gpu 2` with `smooth 2` and force a redraw (page turn): the CPU and GPU frames must look identical (they are bit-identical for var 0); owner confirms by eye on a gradient page and a cream flat.
Timing cells (3 repeats, same cells as L2 b / c / a, plus lab9's 15 s drag for the Fast path to see nothing changed): compare CPU smooth 2 (L2), CPU smooth 1, GPU live smooth 2.
Expected (estimates): `draw_us` of a dithered live frame 12-15 ms at the 385 MHz clock (lab8 var 0 = 11.4 ms, plus 1-3 ms); live `color=` 14-18 ms vs CPU smooth 2 about 19 ms: a small time difference, the point is composer CPU / battery: composer CPU per commit should fall by about the colour-thread time (compare `/proc/<pid>/stat` ticks). PASS: bit-exact; live share of 177 / 180 commits >= 90 % in the page-turn cell (`perf live n=60` histogram: the rest should be `arming` / `pick` / `unvalidated`); median commit not worse than CPU smooth 2 + 2 ms; composer CPU lower than CPU smooth 2. Note the first Regal commit after any `gpu` reset takes the CPU + a self-test (one slow commit).
Variants after var 0 passes (one at a time, each with its own static-screen arming): `gpu_var 3` (dithered, judged against the dithered CPU tetra with the mean limit 3.0: expect a verify(dither) line with a small mean and 0 exact; if the variant fails only the dither goes off: log `fused dither failed its read-back check`), then `gpu_snap 1`.
Abort rules: lab9's list (composer pid change, tombstone, `ret=-1`, `kernel-reject`, unexpected DEAD, wrong / old frame or tearing, GPU job timeout, thermal warning) plus: any visible difference between the GPU-dithered frame and the CPU smooth-2 frame of the same content (var 0 must be identical); a coloured speckle that the CPU smooth-2 frame did not have; the first dithered live frame showing a black / garbage frame (undefined texture: stop at once, `gpu 0`).

## L4 GPU clock while live (READ first; the write is a separate, owner-approved step)
lab9's analysis found the GPU at 385 MHz (OPP index 37 of about 38, util 41-66 %) while live and 950 MHz in the CPU-path cell. Raising it should cut `draw_us` roughly in proportion (11.4 ms -> about 5 ms at the top).
Step 1, read only, before and during a live drag / page-turn cell (root shell). Nodes already used by `gl_win.sh`: `/sys/kernel/ged/hal/gpu_utilization` and `/sys/kernel/ged/hal/current_freqency` (sic). Then list and read, writing nothing:
- `ls -l /sys/kernel/ged/hal/ /sys/module/ged/parameters/ /sys/kernel/ged/ 2>&1`; `cat` of: `/sys/kernel/ged/hal/custom_boost_gpu_freq`, `/sys/kernel/ged/hal/custom_upbound_gpu_freq`, `/sys/kernel/ged/hal/gpu_boost_level` (if present), `/sys/module/ged/parameters/gpu_cust_boost_freq`, `/sys/module/ged/parameters/gpu_cust_upbound_freq`, `/sys/module/ged/parameters/gpu_dvfs_enable` (if present);
- `ls -l /proc/gpufreqv2/ /proc/gpufreq/ 2>&1`; `cat` of: `/proc/gpufreqv2/gpu_working_opp_table` (or `gpu_signed_opp_table`), `/proc/gpufreqv2/gpufreq_status`, `/proc/gpufreqv2/fix_target_opp_index` (reads the current pin, -1 = none) and `/proc/gpufreqv2/fix_custom_freq_volt`; for the older interface `/proc/gpufreq/gpufreq_opp_dump`, `/proc/gpufreq/gpufreq_opp_freq`, `/proc/gpufreq/gpufreq_var_dump`;
- note the file modes and SELinux denials (`dmesg | grep avc | tail`); lab9's analysis says libPowerHal's own write to `/proc/gpufreq/gpufreq_opp_freq` fails.
Record: the OPP table (index -> kHz), the current index during live, whether any node is writable by root at all.
Step 2, ONE write, only with the session's explicit go-ahead, UNTESTED, reverted by writing the "none" value or by reboot. Pick ONE of these, whichever step 1 shows exists and is writable, and use a mid step first, never the top step first: from the OPP table choose the index whose frequency is about 650-700 MHz (not 950).
- `/proc/gpufreqv2/fix_target_opp_index`: `echo <that index> > ...` (revert: `echo -1 > ...`); or
- `/sys/kernel/ged/hal/custom_boost_gpu_freq`: write the value in the unit and direction its own `cat` / the OPP table shows (the index direction differs between kernels: do not assume); revert by writing the value that `cat` showed before, or by reboot.
Then: same live cell as L3, `current_freqency` sampled every 0.5 s as in `gl_win.sh`, expect the sampled frequency to change and `draw_us` to scale about 1/f. Abort: any thermal warning, composer restart, panel misbehaviour, a write that hangs the shell.
