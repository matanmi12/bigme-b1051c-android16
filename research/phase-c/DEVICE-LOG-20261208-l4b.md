# Device log 2026-12-08 23:30-23:55, GPU live series rerun (L4b)

Tablet on test module 0.1.61-lab10 (shim 5c55a324), same boot as the 19:30 install, composer pid 1388 throughout.
Run dir: `research/phase-d/gpu-roadmap-20261208/runs/20261208-233032-l4b/` (scripts, per-cell logs, preflight.txt, end-state.txt).
Reason: the 21:32 L4 session (`runs/20261208-213215-l4/`) was cut off at 22:37, right after the first clock write and before any cell at 683 MHz. The owner asked to start the GPU tests again.

## What was changed on the device (all reverted)
- Runtime props `vendor.debug.hwc.shim.{perf,gpu,gpu_modes,gpu_post,gpu_snap,gpu_var}` during cells; end state all 0 (smooth 2, scroll_wait_ms 0, ct_snap 1, opt 1 left as found).
- `/sys/kernel/ged/hal/custom_boost_gpu_freq`: 37 -> 20 (683 MHz) -> 0 (950 MHz) -> 37. Read back 37 / 385000 at the end. The current-frequency node still showed 902 MHz right after (stale value, GPU power-gated); after one UI action at 23:56 it read 37 / 385000, `g_power_count = 0`.
- `svc power stayon usb` during the run, `stay_on_while_plugged_in` back to 0.
- No reboot, no install, no partition write.

## Results (medians, ms; n = 15-17 full-frame commits per config, so p90 is rough)

| config | app switch commit | Settings page commit | GPU draw (full frame) | ioctl (app switch) | drag commits/s | drag composer ticks/s |
|---|---|---|---|---|---|---|
| CPU, smooth 2 | 44.4 | 37.5 | - | 24.8 | 33.5 | 190 |
| GPU live 385 MHz | 79.3 | 69.4 | 24.2 | 42.3 | 22.3 | 94 |
| GPU live 683 MHz, snap 0 | 44.5 | 43.0 | 14.7 | 29.3 | 26.4 | 100 |
| GPU live 683 MHz, snap 1 | 51.4 | 55.2 | 12.7 (+4.5 blit) | 31.7 | 25.6 | 102 |
| GPU live 950 MHz, snap 0 | 38.7 | 41.1 | 12.3 | 25.2 | 27.5 | 102 |

Composer ticks/s in the page cells: app switch 24 (CPU) vs 20 (live 950), Settings page 32.5 vs 28.
Correctness: armed in one pass at 385 MHz (3 exact self-tests, verified=8); no mismatch, ret=-1, kernel-reject, DEAD or crash in any config. The later configs did not re-arm (the shim kept its validated state across gpu 0 -> 2).
Temperatures: mtktscpu 30-35 C after each config, peak 43.5 C before a 950 MHz cell; battery zone 23.6 -> 26.0 C.

## gpu_var 3, valid retest 2026-12-08 23:57-00:00 (same run dir, arm_v3_950.full.log)
Why the first try was invalid: the shim drops its armed state only in `lv_leave()` on a COMMIT that sees gpu != 2; the arm script set gpu 0 on a static screen (no commit), so the state stayed ARMED with variant 0. Reset recipe (no reboot): gpu 0, force a commit, look for `gpu live: left`, then gpu_var, then gpu 2.
Result at 950 MHz: `variant-check #1 var=3 rows=64 px=158720 exact_diff_vs_cpu_nearest=155207 | vs nearest: max=62 mean=19.991 | vs tetra: max=52 mean=19.409` -> `variant 3 failed its check: live mode continues with variant 0 (nearest)` (limit 3.0). Armed `var=0 (asked 3)`; no var 3 cells possible. CPU nearest vs CPU tetra on the same rows: mean 4.1, max 80. Clock restored to 37, gpu 0, `gpu live: left` logged, composer pid 1388, crash buffer 0.

## gpu_var 4 and gpu_var 2, 2026-12-09 00:01-00:08 (arm_v4arm.*, arm_v2_950.*, v2_950_*, v2_385_*)
- var 4 (exact trilinear, 8 texelFetch): `vs tetra: max=52 mean=19.632` -> failed, like var 3. So trilinear itself does not fit this table; it is not a Mali filtering bug.
- var 2 (tetrahedral, 4 texelFetch): `variant-check #1 var=2 rows=64 px=158720 exact_diff_vs_cpu_nearest=140400 | vs nearest: max=80 mean=4.148 | vs tetra: max=0 mean=0.000` -> bit-exact vs the CPU tetra reference, `ARMED ... var=2 (asked 2)`, every perf1-live line var=2.
- var 2 timing, medians ms (3 reps at 950 MHz, 1 rep at 385 MHz):

| config | app switch commit | Settings page commit | GPU draw (full frame) | drag commits/s | drag draw | drag composer ticks/s |
|---|---|---|---|---|---|---|
| live 950 MHz var 0 (from above) | 38.7 | 41.1 | 12.3 | 27.5 | 7.8 | 102 |
| live 950 MHz var 2 | 40.8 | 42.2 | 11.4 | 27.2 | 7.8 | 102 |
| live 385 MHz var 2 (1 rep) | 71.4 | 79.5 | 19.4 | 20.8 | 13.6 | 93 |

- No new fallback reason with var 2 (only `unvalidated`, 1 per drag). No dither self-test lines were printed in this session (the fused-dither self-test ran with var 0 in the 20:38 L3 session of the same boot), so dither + var 2 on Regal commits was not separately read back.
- End state 00:08: props 0, `gpu live: left` logged, clock 37 / 385000 (current 385000), composer pid 1388, crash buffer 0.

## Not done / not valid
- The `var3_*` files of the first pass (23:50) are a repeat of live 950 with var 0, not a var 3 measurement.
- Ghosting eye test (CPU paced vs GPU live): needs the owner.
- Power draw at a raised GPU clock: not measured.
- `eink_pre_process: eink verify fail` kernel lines appear in every config including CPU (not GPU-specific, not investigated).
