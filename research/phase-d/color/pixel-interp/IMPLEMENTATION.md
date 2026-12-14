# pixel_interp still-only: implementation notes

Date 2026-12-06. Host only: built and unit-tested on the Mac; nothing installed, no device access, nothing published.
Implements DESIGN.md including "Decisions 2026-12-06 (owner)". Source: `work/color-lab-20261206/stillonly/shim/hwcshim.cpp`
(copy of `patched/shim/hwcshim.cpp`, which and `work/shim/hwcshim.cpp` are untouched). Line numbers refer to the new file.

## Knob semantics (as built)

`vendor.debug.hwc.shim.pixel_interp`: 0 = nearest (default in the shim, unchanged), 1 = tetra always, 2 = still-only.
Any other value counts as 0. Read in `refresh_knobs` (via `pixel_interp_poll`, l.639) into the atomic `g_pixel_interp`;
`vendor.debug.hwc.shim.ink == 1` goes into the atomic `g_ink_mode` in the same function. The ink thread's `ink_knobs()`
(l.3353) calls the same poll every 250 ms so the pen paths do not depend on an idle HWC thread.

| Knob | Interactive commits | retetra pass (settled / scroll end / wake / vendor GC16) | ink_realize | ink_settle_step |
|---|---|---|---|---|
| 0 | nearest | no | nearest | nearest |
| 1 | tetra (identical to patched) | n/a | tetra | tetra |
| 2 | **nearest, always** | tetra, unless Pen mode (`g_ink_mode`) | nearest | tetra, unless Pen mode |

Knob 1 deliberately ignores `g_ink_mode`: the requirement "0 and 1 byte-for-byte as patched" wins (the design doc itself
notes that knob 1 is not Pen-gated unless the gate is added). Knob 1 is the developer A/B value.

## What changed (functions, line ranges)

- l.295-304: globals `g_pixel_interp`, `g_ink_mode`, `g_commit_waiting` (atomics).
- l.639-646: `pixel_interp_poll()`, called first in `refresh_knobs()`.
- l.1290-1313: `pixel_tetra_lookup` rewritten (scalar speedups: no `frac[]`/`step[]` arrays or lambda, three-compare ordering, node fast path when all fractions are 0). **Bit-exact, see tests.**
- l.1315-1326: `conv_lookup(in, out, n, bool tetra)`: the tetra branch is taken only when `g_use3d && tetra` (was a global flag), with a run memo (equal neighbouring pixels convert once). The nearest and 1D branches are untouched.
- `g_crowtet` (per-row tag, 1 = row of `g_cproc` converted with tetra): declared l.~1352, allocated and zeroed in `cout_prepare` (l.~1651-1657), set in both branches of `inc_rows` (text and plain), `IncJob`/`inc_convert` carry `tetra` (immutable during the job), `ColorJob.tetra` for `color_rows`.
- l.1440-1471: `RtJob`, `retetra_rows`, `retetra_rows_job`: converts rows with tag 0 from `g_craw` (cached memory, no uncached read) with tetra into `g_cproc`, stamps `g_crowseq[y] = g_cseq`, tag 1. Text enhancement path handled (te_row from `g_craw`).
- l.1739-1752: `refresh_pixel_interp()` now compares the atomic with `g_pi_applied`; any change invalidates cache and tags (as patched) except 0 -> 2, where nothing in the cache is tetra.
- l.1753-1840: `color_apply_inc(..., bool retetra)`: retetra bands of `RT_BAND` = 200 rows over the worker pool, stop between bands while `g_commit_waiting > 0`; log line `retetra: N rows ...` with totals (passes, rows, bails). The main diff/convert pass then uses tetra only if knob 1, or if retetra ran to the end (rows that changed since the last commit get tetra too; if it was interrupted they stay nearest).
- l.1860: `color_apply(..., bool tetra)` (pen boxes); callers: `ink_realize` (tetra only with knob 1, l.~3664) and `ink_settle_step` (l.3498-3500: knob 1, or knob 2 and not Pen mode).
- l.2572-2574: HWC commit hook announces itself in `g_commit_waiting` around `pthread_mutex_lock(&g_commit_lock)`.
- l.~2623: hook passes `retetra = (mode == 4) && !scrolling` (vendor GC16, also the auto N-th page turn with `auto_gc16 2`, which rewrites to mode 4 before the colour pass).
- l.2726-2756: `recommit(..., bool retetra = false)`; `recommit_gc16` (settled, timeout, wake via `g_wake_gc16` -> `g_gc16_internal`) and "scroll end" (l.~3131) pass true, additionally gated on `!g_scrolling`. "after the swipe" and "keyboard pause" (area re-sends) do not.

Diff vs patched: `stillonly/stillonly.patch` (25 hunks): +156 / -55 lines of source. Test script: `stillonly/test/test_tetra.py`.

## Build

Same procedure as `patched/` (`work/shim/build.sh`, NDK 26.3.11579264, byte-identical `build.sh`), new out dir `work/color-lab-20261206/stillonly/out/`.
- Reproducibility check: building `patched/` with this procedure gives stripped sha256 `c1b0c7739272f142728d0e5c1f093e28a641b0fe67b3b1f913236550cd0a80b6` (matches the recorded one).
- **Stripped .so: `work/color-lab-20261206/stillonly/out/hwcomposer.mtk_common.stripped.so`, sha256 `bd6e20e9bd6046d17e482068a24f64a51d78211824bf9bd6a14dda10b24c0634`** (464720 B). Unstripped: same dir, sha256 `6dfcdd8ca295ef0217f55d3a7c448f1cd14f48a41d4a249415800041764cb224`.
- Warnings: 0 (`-Wall -Wextra`, same as the patched build, which also has 0). LUT check passed, `HMI` exported. Strings present: `vendor.debug.hwc.shim.pixel_interp`, `gc16_req`, `cal_lab_slot`.

## Host tests

1. `python3 -I stillonly/test/test_tetra.py patched/shim/hwcshim.cpp stillonly/shim/hwcshim.cpp`: new `pixel_tetra_lookup` vs the original function, **exhaustive over all 2^24 RGB inputs** (alpha also varied) on three tables (random incl. random alpha, ramp, binary extremes): bit-exact in all; `conv_lookup` run memo vs plain loop, 2000 rows (runs, alternating, random; n 1..2480): bit-exact.
2. `python3 -I ink-color-lab/test_math.py stillonly/shim/hwcshim.cpp` (independent double-precision reference, 120000 samples + corners + neutral axis): PASS.
No host performance number for the speedups was taken (Mac, not the A55/A78); measure with the device bench.

## Review: thread safety

- Atomics: `g_pixel_interp`, `g_ink_mode`, `g_commit_waiting` use relaxed/acquire atomics, one int load per pass. Knob changes mid-pass cannot tear: `color_apply_inc` loads `pi` once and derives the job-immutable `tetra` before the workers start.
- Cache and tags: `g_crowtet`, `g_cproc`, `g_craw`, `g_crowseq` and `g_pi_applied` are touched only with `g_map_lock` (MapGuard) held: `color_apply_inc`, `refresh_pixel_interp`, `cout_prepare` (inside `color_apply_inc`). Workers write disjoint row ranges (bands per job, same as the existing `inc_rows`).
- Tag invariant: a tag is written wherever a row of `g_cproc` is written (`inc_rows` both branches, `retetra_rows`); a row converted by the main pass takes the pass's `tetra` value; all rows are rewritten on `force` (table rebuild, `g_craw_valid` false, size change, text/smooth change), which also rewrites their tags; knob changes other than 0 -> 2 zero the tags and invalidate the cache. No path leaves a tag 1 on a nearest row. `g_crowseq` stamping with the pass's `g_cseq` keeps the existing commit-buffer invariant (buffer k equals `g_cproc` for rows with seq <= k.synced) and makes the smoothing step (rows with seq == `g_cseq`) re-smooth retetra rows.
- Interruption: `recommit` and the HWC hook hold `g_commit_lock` during the pass. The HWC thread increments `g_commit_waiting` just before taking the lock (after `ct_pick`, so up to 50 ms of a late client target is not covered) and decrements after. The retetra loop checks it before every band (also before starting) and stops; unfinished rows keep tag 0 = nearest = today's picture. Worst-case block of a waiting commit = one band (200 rows, roughly 3-12 ms by the doc's 59 us/row estimate) plus the normal tail of `recommit`. Other lock takers (ink thread, standby) are not counted and can wait for a whole pass (about 110 ms worst case, not in an interactive path: gc16 thread skips during pen sessions).
- Deadlock: no new lock ordering; `g_commit_waiting` is a counter, not a lock.
- Pen: `g_ink_mode` is read atomically in `color_apply_inc` (retetra) and `ink_settle_step`; with Pen mode the settle boxes are nearest, as the design asks.

## Review: "no extra panel update"

Retetra exists only as an extra argument of `color_apply_inc`; no code path calls `real_mtk_commit`, `recommit` or sets a request because of it. It runs in exactly two places, both of which commit anyway right after the pass: (a) the HWC hook when the commit being processed is already mode 4 (vendor GC16 / auto page-turn rewrite), (b) `recommit` called for "settled"/"timeout"/"scroll end" (settled GC16 request, auto N-th turn with `auto_gc16 1`, wake, scroll_clean 1/2). Area re-sends ("keyboard pause", "after the swipe") pass false. If the pass stops early or the knob is not 2, the same commit goes out with fewer or no tetra rows. The knob 0 -> 2 flip needs no invalidation, so the tile's `gc16_req` bump (E-Ink Control) produces one settled pass; no second update is created by the shim.
Corner: in `recommit` the existing code sends the commit anyway; if rows were re-converted, it carries them. With `scroll_clean 2` (no flash) the re-sent frame can differ from the panel by the dither-level changes the design already accepts.

## Deviations from the design and open points

- Knob 1 is not Pen-gated (see above). Knob value 3 (idle upgrade), `pixel_interp_gap_ms`, `pixel_interp_rows`: not implemented (dropped by the owner decisions / optional).
- The design's per-60-commit counter line is replaced by a limited `retetra:` log line with running totals (passes/rows/bails); no per-commit counters of nearest/tetra rows in the `perf` line.
- Knob read: `refresh_pixel_interp` no longer reads the property per call (was `prop_int` in the patch); it uses the atomic set by the poll. Effect of a `setprop` is seen at the next commit/recommit (HWC thread) or within 250 ms (ink thread).
- Smoothing (`smooth=1`) with retetra: the smoothing step re-smooths the span from the first to the last converted row in one go (existing behaviour); interrupted bands are not smoothed separately.
- The retetra pass runs before the diff of the new client target; rows that differ in the new target are converted once (main pass), rows whose source changed are never converted twice with different methods.
- Module `post-fs-data.sh`, the app and the tile are untouched; shim default stays 0.

## Device test plan (needs the owner; nothing here was run)

Preparation as DESIGN.md 4.1, with these specifics:

> **SUPERSEDED 2026-12-06:** do not swap the shim in place (breaks panel GC16 refresh until reboot). Install via `magisk --install-module <zip>` + reboot.

1. Backup the live shim, note md5. **`perf` must be set before the composer starts**: `setprop vendor.debug.hwc.shim.perf 1`, then the in-place swap (`ctl.stop vendor.hwcomposer-2-3`, `cat new > <module file>`, `ctl.start vendor.hwcomposer-2-3`, restart SurfaceFlinger by hand), then unlock the Dozing tablet. Rollback = swap back or `setprop vendor.debug.hwc.shim.pixel_interp 0`.
2. Knob values to cover: 0, 1, 2 (A/B/C blocks, ABCABC, 40 s each).
3. **Triggering `is_scrolling`**: `adb shell input swipe` goes through InputDispatcher, never reaches einkd, so `vendor.xrz.is_scrolling` stays 0 and the shim sees ordinary quality commits. Options: (a) raw evdev drag as root (wave-4 method: 24-byte `input_event` writes to the touch node, drag tools `/data/local/tmp/{drag,dragup}`, x = 1859 - rawY; list pane at x=1500 in the Hebrew build); einkd reads `/dev/input`, so the flag flips; verify with `getprop vendor.xrz.is_scrolling` during the drag and 0xb2 commits in the log. (b) a real finger scroll by the owner for the final feel test (cannot be automated). (c) For a pure shim path check without einkd: `setprop vendor.xrz.is_scrolling 1` is overwritten by einkd, so not reliable; do not use.
4. Acceptance: with knob 2, Fast scroll gap/commits per second equal to knob 0 (within 1 ms); `retetra:` log shows rows only after the drag ends (scroll_clean 1 and 2), passes/bails counters; tetra rows 0 during the drag.
5. Settled pass: scroll, stop, wait 1.5 s; log `retetra: N rows` then `full refresh (scroll end)`; `screencap` after equals the frame after a `gc16_req` bump (no stale rows). Page turn (KOReader, Gallery): `color=` latency equals knob 0; after the settled GC16 the page shows the tetra look.
6. Interruption: start a scroll (evdev drag) right at the moment of the settle (about 350 ms after the last commit); expect a `retetra ... stopped for a commit` line and no hitch beyond one band.
7. Pen: Pen-mode app (`ink 1`): write, lift, wait 3 s: settle boxes nearest (no colour change in the stroke), `retetra` never runs; a Fast app with knob 2: settle tetra. Keep: stroke then immediate new pen contact (settle interrupted).
8. Knob flips 0 -> 2 -> 0 at runtime: no full-frame cost on 0 -> 2; 2 -> 0 one full nearest pass (check rows counter).
9. Keyboard typing / swipe trail / video: tetra rows 0 (no retetra lines).
10. Owner visual test (DESIGN.md 4.4) with knob 2 after the benches; then the module default 2 and the tile are the later steps.

## Fix 2026-12-06 (device report: manual gc16_req bump showed no retetra with knob 2)

Evidence checked: `work/color-lab-20261206/bench-stillonly/manual-gc16.txt`, `blk*_pi2.hwcshim.log`, `tools/ink-color-lab/ink-color-still-20261206-115535.json`.

**Root cause (from the logs and a code review; not reproducible on the host, so to be confirmed on the device with the new log):**
1. The `retetra:` log line used one rate limiter (burst 20, then every 20th). The same composer process (pid 7293) had already run 21 passes in the scroll bench, so the next logged pass would have been number 40: the manual bump and the A/B flow ran with the line suppressed. Absence of the line was therefore not evidence that no pass ran.
2. The `rows=0/1860` in the `full refresh (...)` line is the main pass (`conv`) only; rows re-converted by retetra were never part of it (`1860` there is `copied` into the commit buffer). So `rows=0/1860` is also expected with a working retetra.
3. No logic fault was found on the gc16_req path: `recommit_gc16` passes `retetra=true`; `refresh_knobs` in `recommit` reads the knob; 0 -> 2 leaves cache and tags valid (all tags 0 after the preceding 2 -> 0 invalidation and nearest pass), so the bands run over all 1860 rows (`g_use3d` true: `vivid_fast 1`, mode 180; `ink` 0; `g_commit_waiting` 0). If it still shows `retetra=0` or a `skipped` line after this fix, the new diagnostics name the reason.

**Changes (no behaviour change for knob 0/1, none to the conversion or the update path):**
- `retetra:` line now carries pass duration and interruption: `retetra: N rows re-converted with tetra in X.X ms, interrupted=y|n [, full pass ...] (totals ...)`. Limiters: passes that did something (rows > 0, interrupted or full): first 200 always, then every 5th; no-op passes (everything already tetra): first 5, then every 100th.
- New `retetra: skipped (1D table in this mode | Pen mode | a commit is waiting)` line (first 10, then every 50th) when knob 2 and a retetra pass were requested but not eligible.
- The `full refresh (...)` line gets `retetra=<rows>` at its end (`-1` = no retetra pass in that commit), so a settled refresh shows its retetra rows directly.
- All of it is in `color_apply_inc` and `recommit` (new `g_pi_last_rt`); diff: `stillonly/stillonly.patch` now +172 / -57.

**Build (new out dir, the earlier artifact is kept):** `work/color-lab-20261206/stillonly/out2/hwcomposer.mtk_common.stripped.so`, sha256 `8d58ce2534d43c150857f4a27aef4107856dfe0eaa63dbecabae32749507ce2d` (unstripped `1da4890ad99b9d98b9fb1156bedf6af87fb4ce973ae83eb6aaaa05265d0abc8c`). 0 warnings. The earlier build stays in `stillonly/out/` (`bd6e20e9...`).
**Host tests:** `test_tetra.py` (exhaustive 2^24 x 3 tables + run memo) bit-exact; `test_math.py` PASS.
**Device check for this fix:** knob 0, bump `gc16_req`; knob 2, bump `gc16_req` on a static page. Expect `retetra: 1860 rows ... interrupted=n` followed by `full refresh (settled) ... retetra=1860`; a second bump logs `retetra: 0 rows` (rate-limited) and `retetra=0`.
