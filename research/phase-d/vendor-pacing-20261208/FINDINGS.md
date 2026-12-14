# Vendor HWC pacing and kernel e-ink ioctl: offline findings (2026-12-08)

Offline reverse engineering of `hwcomposer.mt6877.so` (stock 4.9.0) and the stock 4.19.191 kernel
(e-ink driver v5.03). Nothing here was read from a live device. Tags: [V] read in disassembly or
existing logs, [I] inferred, [U] unknown. Raw kernel notes:
`/private/tmp/claude-501/s/497387657035/scratchpad/re/part2-kernel.md` (scratch, may be cleaned).
Helper: `scripts/propsites.py`. Written by the session from the research agent's report.

## Part 1: HWC pacing

- **Per-frame delay [V].** `CommitPolicy::checkLayersAndSetCommitInfo` (0xefa78-0xefab8): base modes
  0xb2 / 0xb3 / 0xb7 get delay 0. Every other mode gets 80 ms if a handwriting layer is present
  (layer mode word bit 0x40000, written only by `setRefreshMode` @0xd46dc, always 0 on the GSI),
  else 120 ms. So on this ROM the value is 0 or 120. The is_scrolling override to 0xb2 (@0xeff18)
  runs AFTER the delay is computed, which is why the shim hook (0.1.62) was needed. B651 has the
  same constants.
- **Coalescing [V].** `triggerEink` keeps one pending frame and drops the older one (latest wins).
  The 120 ms sleep is the coalescing window. Logs: 3487 processImage calls vs 469 ioctls.
  Skip-same-frame memcmp explains only about 9 % of drops. The 18 MB memcpy is at 0xa48dc.
- **Other sleeps/waits.** The usleep at 0xa865c is the only vendor sleep that matters on the panel
  path. `fps_limit` is dead (`setCommitInfoForJob` rewrites it to 0 every commit). Smart-delay and
  vsync waits are inactive with disable_eink_vsync=1. `waitPresentAfterTs` is video/camera only.
  `antutu_test` forces mode 0xb5, gated to 251 ms in the kernel: never set it.
  `persist.vendor.xrz.fps` (default 60; B651 ships 120) sets the vsync period and needs a composer
  restart.
- **Auto-clean rule [V].** Counts a commit only if its rect is at least 40 % of the screen and at
  least 800 ms passed since the last counted commit; threshold `clean_frequency` (15). It does not
  speed up with the commit rate.
- **B651 `fps_high` / `fps_low` (50 / 40).** They only select the Hyper mode (0x11, 0xa3 or 0xb7)
  from the measured fps: a quality governor. It shows the vendor aims at 40-50 commits/s.

## Shade and typing

- **Shade [V logs, I causation].** Shade frames in 0xb2 are cheap (about 43 ms gaps). Settle frames
  in 0xb4 / 0xb1 cost 130-195 ms each: shim colour stage 105-154 ms, ioctl 20-46 ms. The 120 ms
  debounce merged many heavy frames into one; with wait_ms=0 each is committed (9 vs 6 commits,
  median gap 116 ms). The cost is the heavy commit, not a wait.
- **Typing [I].** Base mode 0xb2, no vendor sleep applies. The 43-52 ms gap is shim colour
  (11-15 ms) + ioctl (about 10 ms) + a 1-2 ms kernel hand-off poll.

## Part 2: kernel update ioctl

- Synchronous and short [V]: dma-buf cpu access + kmap, `eink_pre_process`, `__queue_image`.
- `eink_pre_process` tries two failing file opens plus printks on every update and holds a mutex
  across the queueing; this serialises the vendor commit and the shim's gc16 thread [V].
- 0xb2 / 0xb3: one NEON pass (about 23 MB touched, 3-8 ms [I]). Other modes: 3-4 passes (about
  50 MB, 2-3x the cost [I]). Cost scales with the rect area; the remaining 4-10 ms is probably
  fixed per call [U]. A cheaper call exists only through a smaller rect; `format`=0 is not cheaper.
- Overload [V]: ring of 10 nodes, newest pending dropped, never blocking; same-mode full-screen
  updates supersede pending ones; no kernel fps limiter. The kernel STARTS about 7 DU updates/s in
  0xb2 and about 20/s in 0xb3, whatever the arrival rate [as reported; verify on the device].
  The panel waveform (about 140 ms per full-screen DU update in 0xb2) is the ceiling.
- Trap: mode 5 / 0x405 without a following INIT makes every ioctl poll up to about 0.6 s.

## Candidates, ranked

1. Cheaper Regal/HD (0xb4 / 0xb1) commits: profile and optimise the 105-154 ms shim colour stage.
   High effect on everything that is not scrolling (shade, app switch, page turn).
2. Debounce only for non-fast modes: keep 120 ms (or try 30-40 ms) there, keep the cut for scroll.
3. Send the damage rect instead of the full frame (typing, cursor): less kernel work per call.
4. Skip the vendor 18 MB memcpy at 0xa48dc: CPU saving only (was a NO-GO on 28.11 by another route).
5. `persist.vendor.xrz.fps` = 120: unclear effect, needs a composer restart (reboot).

Also worth an eye test (session's note): scroll mode 0xb3 (shim `scroll` 179) with the wait removed,
since the kernel starts about 20 updates/s in 0xb3 versus about 7/s in 0xb2.

## Device tests, in order

1. `commit_height` sweep (1860, 930, 240, 60) in 0xb2 and 0xb4 to fit fixed vs per-pixel ioctl cost.
2. Shade re-test with non-fast wait values 0, 40, 120.
3. Stage timers in the 0xb4 colour path.
4. `getprop | grep xrz` for live values.

## Not determined

Smart-delay listener behaviour on the real-vsync path; Platform+0xad defaults for video pacing;
why the shim colour stage takes 105-154 ms in 0xb4 (shim code, to be profiled); ION heap
cacheability; the `msleep(20)` at 0x7ecb1c; live property values.
