# ct_snap: torn client-target reads (lab6, 2026-12-08)

Source: work/shim/hwcshim.cpp (sha256 96d3ba67...), diff against lab5: shim-ctsnap.diff. Knobs (read per frame by refresh_knobs):
`vendor.debug.hwc.shim.ct_snap` 0 (default, old path) / 1, `vendor.debug.hwc.shim.ct_fp` N (0 = off; every N-th colour pass).

## Mechanism (AOSP, frameworks/native/services/surfaceflinger, main)

- `DisplayHardware/FramebufferSurface.cpp`: `advanceFrame()` acquires the next buffer, remembers the current one as `mPreviousBuffer`
  (`mHasPendingRelease = true`) and calls `mHwc.setClientTarget(...)` with the buffer's acquire fence. `onFrameCommitted()` (called from
  `Output::presentFrameAndReleaseLayers` right after `presentFrame()`, `RenderSurface::onPresentDisplayCompleted`) releases the PREVIOUS buffer
  with `addReleaseFence(previous, mHwc.getPresentFence(displayId))`. So buffer B(s) is released after the present of frame s+1, and its release
  fence IS the present fence the HWC returned from presentDisplay for frame s+1 (SF's next render waits on it before writing).
- `CompositionEngine/src/RenderSurface.cpp`: `dequeueBuffer()` runs in `Output::composeSurfaces` at the START of a client composition (before the GPU
  render), `queueBuffer()` + `advanceFrame()` (= our setClientTarget) after the render was submitted. `SurfaceFlinger::maxFrameBufferAcquiredBuffers`
  = 2 (sysprop default), consumer max acquired = 1 (+1 while acquiring), one dequeued: a 3-buffer queue (the ring shows exactly 3 distinct
  dma-buf inodes cycling, e.g. 39488/39492/39496 in lab5 runs).
- Free buffers are dequeued FIFO. Frame s in B1, s+1 in B2, s+2 in B3 (B(s-1)), frame s+3 dequeues B1 = B(s) (released by present s+1).
  Frame s+3's compose starts after frame s+2's present returned, so SF may start writing B(s) while the shim ring's newest entry is
  still s+2 (the entry s+3 only arrives with setClientTarget after the render was submitted).
- The shim reads asynchronously (OverlayEngine commit thread, ~20 ms pass, at 44-52 fps = 20-23 ms per frame) and its pick is often older
  than the newest (unfinished newest, lock wait), so the read window easily spans the s+2 / s+3 boundary: torn frames.

## Present fence (what the shim sees)

hook_presentDisplay passes the vendor's call through (0.7-1.1 ms) and returns the vendor's `outFence` unchanged (lab5 log: valid fds, e.g.
fence=162). The shim never looked at it. Lab6 adds, with ct_fp > 0 or perf >= 2, a `poll(fence, 0)` right after the call (non-consuming) and
counts calls / already-signalled / no fence (in the `perf ctsnap n=60` line, lifetime numbers). If the vendor fence is signalled already at return
(or signals when the vendor's job is queued, not when the panel/kernel is done) the release of B(s) is effectively immediate and nothing
stops SF from reusing it: that is consistent with the tearing. What the vendor's fence is tied to (kernel commit done vs. job queued) is
NOT visible from the shim; the counters only show "signalled at return or not". A real fix would be to hand SF a present fence that also
waits for the shim's read of the client target (merge of the vendor fence and a shim fence) - not done here, see open risks.

## Safety rule (ring sequence numbers)

Picked entry s (inode I) is safe to have been read iff, at the END of the read window:
`newest - s <= 1` AND no entry with sequence > s carries inode I, where the distance limit is 1 only while the ring shows >= 3 distinct
buffers (else 0: with 2 buffers s+2 reuses B(s)). `newest == s` certain, `s+1` safe (frame s+2 goes to the third buffer), `>= s+2`
unsafe (frame s+3 may already be writing B(s) before it shows up in the ring). An entry that left the ring is invalid. Since the sequence is
monotonic, a check at the end covers the whole window. Confidence: medium-high. Sure: AOSP release timing (previous buffer after the next
present, FIFO dequeue, 3 buffers observed). Assumed: SF queue depth stays 3 and the vendor present fence does not delay the release more
than that (if it did, the rule is merely conservative). Not provable from the HWC side: the rule says "could have been", never "was".

## Design

- `hook_setClientTarget` stores the dma-buf inode of each ring entry (`CtRef.ino`, fstat of the ion fd, under g_lock).
- Pick (`ct_pick_locked`, ct_snap 1 only): additionally skips an entry whose inode re-appeared in a newer entry (it is being or was re-rendered).
  The GPU shadow uses the same pick (`ct_pk`, `ct_fd` are updated by a retry; GPU shadow code untouched).
- `color_apply_inc` (ct_snap 1): retetra block as before; then
  1. phase 1 `inc_scan`: per row memcpy from the client target, memcmp with g_craw; on a difference store into g_craw and mark g_cchg[y] = 1
     (multi-threaded with the pool, no conversion);
  2. `ct_validate_locked` under g_lock (newest vs picked sequence, inode re-appearance, distinct buffers);
  3. not valid: `ct_pick(50)` (newest complete, waits for an unfinished newest like the normal pick), if it is a newer entry and mappable: END/START
     dma-buf sync switch, scan again (marks accumulate, clear only before the first scan), at most 2 retries; still invalid: go on and count it;
  4. dma-buf read sync ends here (the client target is not read again in phase 2);
  5. phase 2 `inc_convert_marked`: rows with g_cchg (or all with force) are converted from g_craw into g_cproc exactly like inc_rows_plain
     (same conv_lookup, g_crowseq / g_crowtet stamps, copy-out of rows newer than the buffer's `synced`); text > 0 reuses the text branch of
     inc_rows (it already converted from g_craw with g_cchg flags). The smoothing step, which follows, reads g_cproc / g_crowseq unchanged.
- ct_snap 0: the old inc_convert, byte-identical behaviour (extra work only for the evidence: one g_lock validation when ct_fp or perf >= 2).
- Retry correctness: marks are only set, never cleared by a later scan, so after scan 1 (possibly a torn mix of two frames) and scan 2 the
  marked rows are a superset of the rows where g_craw differs from what g_cproc was converted from; scan 2 covers every row, compares and
  overwrites each row that differs, so g_craw equals the last scanned buffer row by row whatever scan 1 wrote and the convert phase sees
  one consistent frame (extra marked rows are just converted again to the same values; a still-unvalidated final scan is as consistent as
  today's pass and the next pass re-diffs against the real content). The g_crowseq stamps of redundantly converted rows only cause
  harmless extra copy-out rows.
- Lock order: color_apply_inc holds g_map_lock (MapGuard) and now takes g_lock briefly (validate, ct_pick). No code path holds g_lock while
  taking g_map_lock (audited: every g_lock region releases before mapping), so no inversion. A retry's ct_pick may wait up to 50 ms for a fence
  while holding g_map_lock (pen ink thread maps wait) - rare.

## Counters / logs

- `perf n=60` window adds `perf ctsnap n=60 ...` (when ct_snap or ct_fp): passes, scans (incl. retries), retries, unvalidated, noring, reapp_end,
  scan_us / conv_us mean/max (wall), dist_pick and dist_end histograms (0/1/2/3+), fp checked / changed, present fence counters, lifetime totals.
- perf >= 2: `perf1 ctsnap` per commit (scans, retries, valid, dist_pick, dist_end, distinct, scan/conv wall us).
- ct_fp N: `ct fp: ct_snap=. result=TORN|clean changed=k/48 window_us=. seq ino newest_at_pick dist_pick dist_end reapp distinct valid scans retries`.
  The fingerprint = the existing 48-row sparse row hash (same algorithm as gpush::fp_take) of the picked client target taken inside the pass,
  before and after the read window (ct_snap 0: the whole inc_convert; ct_snap 1: the last scan). No GPU needed. 48 of 1860 rows: a change confined
  to other rows is missed (a lower bound on torn frames).

## Device run (one boot, A/B)

`setprop vendor.debug.hwc.shim.perf 2; ct_fp 1` (or 2), identical scripted swipes/page turns; run A with `ct_snap 0`, run B with `ct_snap 1`.
Measure: fraction of `ct fp` lines with `result=TORN` (target: ~11 % -> ~0), `dist_end` histogram, `retries` / `unvalidated` rates, `scan_us`
vs old pass wall (colour us in perf1), e2e / gap in the perf lines (no slowdown expected: scan ~6 ms + convert; retries add one scan),
`fp_changed` in the window line. Also read `present_fence` counters for the release-fence finding.

## Open risks

- Validation says "could have been re-rendered"; with maxd 1 a quick frame s+2 + early s+3 render is the only residual risk; a window that ends at d=1 is
  assumed safe. If ct_fp still shows TORN at d_end<=1 the 3-buffer / release-fence assumption is wrong (then the rule needs d <= 0).
- A retry rescans (+6 ms) and may wait on an unfinished newest (<= 50 ms) - latency in the rare tail; frame rate of SF (44-52 fps) means retries may be
  frequent when the pick is older than the newest (check the retry rate).
- Mac timing: two-phase costs about +5..15 % on the pass (extra g_craw pass), device numbers needed.
- Fingerprint is sparse (48 rows). The GPU shadow's own pre/post fingerprints are on the originally picked buffer; after a retry they
  show a legitimate change.
- The root fix (delaying SF's reuse by returning a merged present fence) is untested design only.
