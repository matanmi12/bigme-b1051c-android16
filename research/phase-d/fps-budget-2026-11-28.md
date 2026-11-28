# Frame-time budget of the vendor commit path, 2026-11-28

Trigger: the `abhifx/Hibreak_S_BW_GSI` repo (60 commits/s on the mono HiBreak by removing a CPU copy/convert). Question:
where do our ~27-37 ms per panel update go, and is there something cheap to remove?

Raw data: `research/phase-c/20261128-fps-budget/` (`s1_analysis.txt`, `s1_analyse.py`, `s1_driver.sh`, per-round logs).
Tablet state after the session: production shim 0.1.55 (`e9962236`) restored and hash-verified.

## Method

- Instrumented shim (`ea9c74a0`, source = `work/shim/hwcshim.cpp` with knob `vendor.debug.hwc.shim.perf`; pre-change
  source in `backups/hwcshim-pre-perf-20261128.cpp`). With `perf=0` at composer start no extra GOT slot is patched.
  `perf=1` prints one `perf n=60 ...` line per 60 vendor commits; `perf=2` adds one `perf1` line per commit. Pass-through
  hooks on the vendor's `memcpy` / `memcmp` / `sync_wait` time the work inside `processImage`.
- Load: 6 drags of 3000 ms in the Settings list pane per round (`input swipe 1500 1900 1500 700 3000` and back). The list
  pane is at x=1500 in the Hebrew RTL layout; x=300 (used by the October bench scripts) is now the static pane.
- Loaded in place (`cat` into the module file, same inode and label), composer stopped/started, SurfaceFlinger restarted by
  hand (init does not restart it when the composer goes). No reboot, no partition writes.

## Result: per commit, Fast 178 (Extreme 179 is the same within noise)

| Stage | Thread | Avg | Note |
|---|---|---|---|
| `hook_mtk_commit` total | commit thread | 26.4-26.7 ms | this is the commit-to-commit gap (median 26.5 ms, p90 31.4 ms) |
| - shim colour pass | commit thread | 16.5-16.9 ms | 4 threads; `vivid_fast 0` saves only ~1.7 ms, so it is memory-bound, not LUT-bound |
| - kernel ioctl | commit thread | 9.6 ms | not ours to change |
| - knobs + classification + ct_pick + lock | commit thread | ~0.15 ms | `refresh_knobs` = 0.12 ms |
| vendor `processImage` | other thread, overlaps the commit | 9.0 ms | ~1.4 calls per commit |
| - its 18 MB `memcpy` | | 7.8 ms | the copy nobody reads does run |
| - its 18 MB `memcmp` | | 0.3 ms | exits early on changed frames |
| - client-target fence wait | | 4.7 ms | |
| `EINK_WAIT_VSYNC` ioctls | | none seen | |

The commit thread is the bottleneck: colour + ioctl = 26 ms = the gap. `processImage` runs in parallel with the previous
commit (present-to-commit-return is only ~11.7 ms and `pi2c` is 0), so the vendor's redundant copy is NOT on the critical
path. It costs about 8 ms of one core per frame and competes for memory bandwidth, nothing more.

## A/B tests (same load, alternating rounds)

| Knob | Result |
|---|---|
| `vendor.debug.hwc.shim.color_threads` 4 -> 6 -> 8 | colour 16.6 -> 12.0 -> 9.3 ms; commit 26.3 -> 21.1 -> 18.8 ms; commits per round +22 % / +33 % (about 30 -> 39 per second over the round); composer CPU +15 % / +20 % |
| `vivid_fast` 1 -> 0 | colour -1.7 ms; not worth the greyer Fast mode |
| `vendor.xrz.anti_flicker_enabled` 1 -> 0 | no change on this load |
| `vendor.xrz.disable_eink_vsync_for_fast` 1 -> 0 | no change (already 1 = stock value) |
| `debug.sf.luma_sampling` unset -> 0 | no change |

Regal 180: one round only, ~5 commits/s, panel-bound as before.

## Conclusions

1. The only cheap win found is `color_threads 8`: about a third more commits per second for about a fifth more composer
   CPU. It is an existing runtime knob.
2. Skipping the vendor's 18 MB copy (the HiBreak repo's trick) would not raise the commit rate here; it would only save
   CPU. Not worth its risk (black frames, same-frame detection, GC16/standby/pen paths) for speed. Parked.
3. `refresh_knobs`, vsync waits, luma sampling: nothing to gain.
4. Floor with today's design: ioctl 9.6 ms + colour. Getting well past ~50 commits/s needs the colour pass off the commit
   thread (pipelined with the ioctl) or on the GPU. Not planned.

The October figure of ~37 ms per update came from short 400 ms swipes with idle gaps inside the average; with continuous
drags the gap is 26-27 ms.
