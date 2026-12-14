# Colour pass optimisation, bit-exact (2026-12-08, host only)

Written by the session from the optimisation agent's report. Nothing here is measured on the tablet.
Source: `work/shim/release/hwcshim-0.1.64-wip.cpp` (sha256 78a0c21c…, = 0.1.63 + the changes below).
Diff vs 0.1.63: `opt.diff`. arm64 build: `work/shim/out/0.1.64-wip/` (stripped .so sha256 1c688c20…).
Benchmark tables: `final_table.txt`, `final_mixed.txt`; harness sources and raw results in `host/`
(scripts still hardcode scratch paths under /private/tmp/claude-501/s/497387657035/scratchpad/host-0164/).

## Where the 105-154 ms of a Regal/HD commit goes

Not the per-row changes: the MODE FLIP 178 -> 180/177 (`smooth != g_csm_last` in `color_apply_inc`).
The flip forces re-conversion and re-copy of all rows, an invalid g_csm, and a whole-frame
Floyd-Steinberg (FS) smoothing from row 0. On the device the 14.6 ms p10 is the partial pass and the
99 ms median is the flip. Mac shares of 0.1.63 (4 threads, 1860-row app switch, mode 180):
FS smoothing 83 %, convert 10 %, scan 3.6 %, copy 2.7 %. FS is bound by its dependency chain.
Calibration: the Mac is about 17.6x faster than the tablet (0xb2 600 rows: 1.11 ms vs 19.5 ms);
the Mac flip scaled by that ratio gives about 163 ms vs 105-154 measured.

## Changes

1. FS smoothing: 3 channels per NEON vector, error carries in registers, 4-row wavefront per strip,
   same 8 strips and boundaries, strip jobs queued 0,2,4,6,1,3,5,7; unchanged rows only propagate
   error. Whole-frame FS 2.7x faster on the Mac (1 and 4 threads).
2. Soft force: on a smoothing-only flip rows are restamped and copied as before but converted only
   if changed or tagged wrong.
3. Dynamic 16-row chunks for scan, convert, copy-out and retetra (text passes keep static bands).
4. `conv_nearest`: skips groups of 8 equal pixels, vector indices + gather; tetra gets the equal-run skip.
5. `scan_row`: in-place compare and copy, 64 B at a time.

## Mac results (median ms per commit, 4 threads)

| Scenario | 0.1.63 | wip | Gain |
|---|---|---|---|
| 0xb2 scroll, 600 rows | 1.11 | 0.42 | 2.6x |
| 180 app switch | 9.3 | 3.95 | 2.3x |
| 180 shade, 1100 rows | 5.9 | 2.7 | 2.2x |
| 180 -> 178 flip back | 1.43 | 0.52 | 2.7x |
| typing at 180 | 0.58 | 0.41 | 1.4x |
| mode 4 (tetra) | | | 1.8-2.0x |

## Device estimate (not measured)

- 0xb2: scan 6.5 ms -> about 5-6.5 (uncached-read bound, low confidence); convert 12-15 ms -> about
  4-6 ms (medium confidence). Total about 10-12.5 ms instead of 18-20.
- 0xb4/0xb1 flip and app switch: 105-154 ms -> about 45-65 ms (medium confidence; open question is
  whether the A55 cores gain as much as the Mac).

## Bit-exactness evidence

Side-by-side against the original 0.1.63 code after every commit: all three commit buffers, g_craw,
g_cproc, g_csm, g_csm_in, stamps, tags, marks, counters, return values. 20,220 commits in 372
sequences, 0 differences (threads 1/2/3/4/8, ct_snap 0/1, smooth, text 0/40/100, pixel_interp 0/1/2,
mid-sequence mode and knob switches, forced passes, about 2,500 scripted retries). FS probe: 50,000
random trials match. `conv_nearest` checked over all 2^24 RGB values. ASan/UBSan 600 commits clean,
TSan 120 commits clean. Mutation check: 12 of 17 deliberate defects caught (3 equivalent mutants,
2 never applied). Golden tests pass.

## Left out

Bit-exact but not done: NEON tetra (about 1.5-2x on GC16 passes), int16 FS lanes (about 1.3x), merging
scan and convert (10-20 %). Not bit-exact (would change output): per-strip FS span and restart,
keeping g_csm across a flip. g_layers damage is not exact, so it was not used. Fusing the copy-out
into the FS pass measured slower and was removed.

## Device test plan

1. Package as a test module on top of 0.1.63 and install via Magisk + reboot.
2. perf=2, same raw-evdev scenarios as the lab runs: dense drag (0xb2), shade open/close, app
   open/close, typing. Compare colour-pass medians and p90 with 0.1.63 from the same boot is not
   possible (one shim per boot): compare with research/phase-d/ct-tear-20261208/runs/20261208-005602/.
3. Pass: 0xb2 colour median <= 13 ms; 0xb4/0xb1 flip commits <= 70 ms; no ret=-1; identical look
   (owner's eyes; optionally byte-compare a dumped commit buffer against the host model).
