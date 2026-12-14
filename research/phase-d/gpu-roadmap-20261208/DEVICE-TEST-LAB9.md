# Device test plan, lab9 (for when the tablet is back). Nothing here has run.

Package: `work/module/test/b1051c-eink-compat-v0.1.61-lab9.zip` (module.prop 0.1.61-lab9; shim = `work/shim/out/lab9/hwcomposer.mtk_common.stripped.so`). Install through the Magisk app (owner), reboot once. The module's post-fs-data now also sets `scroll_wait_ms 0`, `ct_snap 1`, `opt 1` at boot; it never sets a gpu knob.
Rules: perf 2 only during measuring cells; set every knob by hand from a root shell; set `gpu_var` BEFORE `gpu 2`; abort = `setprop vendor.debug.hwc.shim.gpu 0` (live leaves cleanly) and, if the panel or composer misbehaves, reboot. Reset after each cell: gpu 0, perf 0, pace_ms 0, fcp_skip 0, gpu_snap/gpu_fence/gpu_post 0. Use the cell scripts of `research/phase-d/lab8-20261208/runs/20261208-101305-gpulive3/` (gl_cell.sh, gl_win.sh, gl_an.py; `an1.py` / `an2.py` in this directory for the stage budget and gaps). Arming that worked: Settings open and STATIC, `setprop gpu_var 0; gpu_verify 8; gpu_cmp 30; gpu 2`, wait 3 s, then the very slow raw-evdev drag `gs_vslow.txt`; 15 s drag `gs_drag15.txt` for measuring. Every cell: same screen (Settings list), same drag file, 3 repeats, report medians and p90 of an1.py.

## T0 CPU-only checks (no GPU), 10 minutes
1. Boot, `getprop | grep hwc.shim` shows scroll_wait_ms 0, ct_snap 1, opt 1. logcat shows the lab9 shim loaded, no W/E lines.
2. perf 2, base cell (gpu 0, defaults), drag15 x3: expect lab8 base0 numbers (0xb2 ~32/s, commit 25.7 / 39 ms, prep 6.3). This is the control.
3. `fcp_skip 1`, same cell: expect prep < 0.5 ms, commit ~19 ms, commits/s up. PASS: prep median < 1 ms and no "auto full refresh" side effect visible; note: while scrolling no page counting (owner call). FAIL/abort: any visual difference of the frames.
4. `pace_ms 38` (fcp_skip 0 and 1): gap median 38 +- 3 ms, p90 < 55. `pace_ms 27`: gap median 27-28. PASS = median within 3 ms of the target. Interaction: `scroll_wait_ms` 10/15 changes nothing for 0xb2 commits (check: same gaps) - confirms pace_ms is not redundant.

## T1 GPU clock (read-only first)
`ls /sys/kernel/ged/hal /sys/module/ged/parameters /proc/gpufreq`, `cat .../current_freqency .../gpu_utilization` before, during gpu 2 var 0 drag. Expect 37 / 385000 again. Any boost write (custom_boost_gpu_freq / gpu_cust_boost_freq / gpufreq_opp_freq; direction of the index must be read from the node's own description or the table in /proc/gpufreq) only with the owner's OK, one value at a time, reboot reverts. Measure draw_us with the clock at 385 and at a higher step: expect draw_us scale ~ 1/f (11.4 -> ~5 at 950 MHz).

## T2 Arming and the three self-test changes (gpu 2, var 0)
1. Arm on a static screen: expect `ARMED after 3 validated self-tests (n tries, m inconclusive)`, var=0 (asked 0).
2. Arm while dragging fast (start the drag first, then set gpu 2): expect `inconclusive (#k)` lines (first 5, then every 20th), NO "never validated", state stays ARMING; stop the drag, it arms within a few commits. PASS: no DEAD. FAIL: DEAD for any inconclusive reason.
3. `gpu_var 1` BEFORE gpu 2 (the old failure): expect `variant 1 differs from the CPU tetra reference by mean X ... (limit 3.0)`, then `variant 1 failed its check: live mode continues with variant 0`, ARMED with var=0. PASS = no DEAD. Record X (expect ~13 again).

## T3 Trilinear fix (each: gpu_var N set before gpu 2, static screen arming)
`gpu_var 3`: expect `variant-check #1 var=3 ... vs tetra: max<=50 mean<=1.0` and ARMED var=3. Then `gpu_var 4` (reference), `gpu_var 2` (tetra, limit 1.5). PASS for var 3: mean vs tetra <= 1.0 (host model says 0.2-0.56) and verify #1..#8 no DEAD. If var 3 fails but var 4 passes: the 2D table/tile upload is wrong (look at max / first pixels in the log). If both fail while tetra passes: the problem is a general `texture()` filtering fault; use var 2 only for settled frames. Record draw_us for var 0 / 3 / 4 / 2 at the 385 MHz clock (expect ~10 / ~13 / ~20+ / ~26). Visual: owner looks at a grey ramp page and a colour photo with var 0 vs var 3 (var 3 is the smooth look of the CPU "retetra" frames; var 0 is nearest).

## T4 Snapshot (`gpu_snap 1`, var 0 or 3, drag15 x3 vs the same cell with gpu_snap 0)
Measure per an1.py: colour median / p90, retries histogram (now blit retries), `blit_us`, draw_us, commit, commits/s, composer RSS (+18 MB expected), fds. PASS: p90 of the colour stage lower than gpu_snap 0 (lab8: 34-38 ms) and median not worse than +2 ms; verify #1..#8 pass; no `unvalidated` fallbacks above 3 %. ABORT: DEAD, any `kernel-reject`, composer restart, or colour p50 > 20 ms (blit too expensive at this clock).

## T5 Fence (`gpu_fence 1`, and combined with gpu_snap)
Expect no log line "fell back" other than at most the first frame; measure draw_us / commit vs fence 0: expect equal within 0.5 ms (earlier result). Keep or drop on the numbers; no pass/fail risk beyond the existing sync code.

## T6 ioctl 12.8 vs 9.9
`gpu_verify 0` (no CPU read of the output) vs `gpu_verify 8` (first 8 frames only: also compare frames 20-60 of a cell): expect ioctl unchanged beyond frame 8 either way. If live ioctl stays ~+3 ms vs the CPU cell: kernel-side invalidate of a GPU buffer (hypothesis). Optional: log per-commit ioctl vs buffer index (3 buffers) to see whether one buffer is slower.

## T7 Ghosting (owner, eyes, blind where possible; same drag content, same light)
Cells (owner does not know which is which; coordinator keeps the list; 3 passes each, score ghosting 0-5 on the same screen areas):
 a. CPU path, defaults (lab8 baseline)  b. CPU + `pace_ms 38`  c. CPU + `pace_ms 38` + `fcp_skip 1`  d. live var 0  e. live var 0 + `gpu_snap 1`  f. CPU + `color_threads 2`.
Interpretation: if b ~ d and a worse: cadence explains it, and pace_ms gives the benefit without the GPU. If d better than b: something about the GPU frames (frame choice / content timing) - then the test e and a log of seq/newest per commit follow. If c shows MORE ghosting than b: the page-count full refresh (auto GC16) was doing useful cleaning during scrolls - keep fcp_skip off. Capture `dmesg` `update image` order/time for each cell (count per second, and the number of consecutive updates < 20 ms apart).

## T8 Post stage (`gpu_post 1`, var 0, snap 0 and 1)
Measure draw_us with post 0 vs 1 (expect +4-6 ms at 385 MHz); verify frames are skipped (log shows no verify lines while post is on). Owner looks at a gradient page: it must show a clean 16-level ordered pattern (that is the placeholder, not the real dither). PASS: no GL error, no DEAD, cost recorded. This only measures the cost of a two-stage pass.

## T9 Combined candidate, 15 s drag x3 and a typing/shade/app-switch cell
`gpu_var 0 or 3`, `gpu_snap 1`, `fcp_skip 1`, `pace_ms 0`; compare with lab8 live1 (23.8/s, commit 37.0, colour 13.5 / 34.5, ioctl 12.8): target commit <= 29 ms median, colour p90 <= 24 ms, commits/s >= 30. Watch: composer cores (was 2.05 CPU / 1.08 live), RSS (+42 MB lab8; expect +60 with the snapshot), fd count stable, no tombstones, `perf live` lines (fallback histogram, resync passes).

## Abort rules (any cell)
Composer pid changes, tombstone, `ret=-1`, `kernel-reject`, DEAD message other than an intended one, panel showing a wrong/old frame or tearing, GPU job timeout line, battery/thermal warning. Action: gpu 0 first; if the next commits are not CPU-path, reboot. Never run `gpu 2` from post-fs-data. Never use refresh mode 183.
