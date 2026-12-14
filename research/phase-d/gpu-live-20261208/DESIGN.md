# GPU live mode ("stage 2"), lab7, 2026-12-08

Status: design written BEFORE the implementation. Line references in sections 1-3 are to the lab6 source
(`backups/hwcshim-0.1.61-lab6-20261208.cpp`, sha256 96d3ba67...). Section 12 maps them to the lab7 source after the change.
Nothing here ran on the tablet. Default is off: `vendor.debug.hwc.shim.gpu` 0 = off (code path unchanged), 1 = shadow (unchanged),
2 = live. The knob is read per commit and never set persistently.

## 0. Summary of the mechanism

For a qualifying commit the CPU colour pass (`color_apply_inc`, 17-25 ms wall on 4 threads, ~1.8 cores) is replaced by:
pick (`ct_pick`, as today) -> wrap the client target (cached EGLImage slot, as the shadow) -> draw it through the baked 64^3 table into
one of 3 rotating GPU output AHardwareBuffers (variant 1 = hardware trilinear by default) -> `glFinish` -> `ct_validate_locked`
(retry with the newest entry, at most 2 times) -> the kernel update struct gets that output buffer's dma-buf fd -> `real_mtk_commit`.
Anything that goes wrong falls back to the unchanged CPU path for that commit. After a GPU commit the CPU caches are stale and the next
CPU commit is a forced full pass.

## 1. Feature inventory: what modifies the output or depends on the CPU caches

"live v1" = handled on the GPU. "CPU" = the whole commit goes through `color_apply_inc` as today (reason code in the logs).

| # | Feature (lab6 line) | Touches output / CPU cache? | Live v1 |
|---|---|---|---|
| 1 | no-layer commit skip (3723-3733), pen-ink hold (3735), standby hold / display off (3742) | return before any colour work | n/a (never reach live) |
| 2 | commit_stride / commit_height / commit_format knobs (3752-3754) | change the update geometry | CPU `geom` (also `commit_use_ct`=0, see 8) |
| 3 | commit_mode knob, vendor-GC16 -> app-mode rewrite after a scroll (3766-3779), scroll Extreme rewrite (3781), video mode rewrite (3921), Regal 177->180 (3932) | change `mod.mode` only | supported: decided by the FINAL mode (row 5) |
| 4 | nav_only / nav_split (4040, 4032: strip + rest as 2 commits, 4091) | partial rect, second commit from the same buffer | CPU `split` |
| 5 | mode gate | text enhancement exists in 177/180/4, smoothing in 177/180, retetra in 4, GC16 prep in 4 | live only for 0xb2 (178) / 0xb3 (179) by default; knob `gpu_modes` 1 adds 177 / 180 (still only when smooth = 0 and text = 0). 4 (GC16), 0x10 (A2), 0x2 (DU): CPU `mode` |
| 6 | ime_only / ime_split (4072, 4052: keyboard area, rest deferred to the helper, `g_ime_rest`) | partial rect + deferred second commit | CPU `split` |
| 7 | text enhancement (`text_mode`, 825; colour pass text branch 1523-1541, `g_cte_last` 2058) | filters the SOURCE rows (3x3), output row y depends on rows y-1..y+1, needs `g_craw` + `g_cchg` | CPU `text` whenever text > 0 for this mode |
| 8 | HD 256 Floyd-Steinberg smoothing (`smooth_mode`, 864; 2167-2183: `g_csm`, `g_csm_in`, `g_csm_valid`, `g_csm_last`, forces a full pass on toggle 2056) | error diffusion across the frame, own caches, `mod.dither = 0` (4014) | CPU `text` (smooth > 0) |
| 9 | retetra / still-only tetra "Blend" (2066-2110; only `(mode & 0xffff) == 4 && !scrolling` and `recommit(..., retetra)`), `pixel_interp` 1 (tetra always, 2070) | CPU conversion with tetra; row tags `g_crowtet` | mode 4: CPU. `pixel_interp` 1: CPU `pi1` unless `gpu_var` = 2 (tetra on the GPU, then the same look). `pixel_interp` 2 (production): normal commits are nearest on the CPU, the GPU makes them trilinear: see section 6 |
| 10 | GC16 / settled full refresh / scroll_clean / standby / wake (`recommit` 4115, `standby_commit`, helper threads) | `recommit` calls `color_apply_inc` itself and re-sends the last commit (`g_last_update.fd`) | never live: they run on the CPU path, so they are the "next CPU commit" of section 4 (forced full pass) |
| 11 | gc16_prep (4161-4170), `fast_dither` (3992-3995) | only the `dither` field of the update struct (and a prep GU16 inside `recommit`) | supported (struct fields only; the GPU frame is the same pixels) |
| 12 | colour tables (`build_tables` 1259, `g_tab_gen`, `g_use3d`); 1D curve path (`g_use3d` false: contrast/brightness only) | table state under `g_map_lock` | live rebuilds the table like `color_apply_inc` (2039) and needs 3D; 1D path: CPU `1d` |
| 13 | `refresh_pixel_interp` (1961): knob change forces a full pass and resets tags | CPU caches | CPU-side only; the forced pass after live covers it |
| 14 | `cout_prepare` (1861): 3 CPU output buffers, `g_craw` / `g_cproc` / `g_crowseq` / `g_crowtet` / `g_cchg` (re)allocation | CPU caches | live never allocates or touches them except the invalidation of section 4 |
| 15 | ct_snap two-phase pass + validation + re-scan (2111-2164) | CPU read window | replaced by the GPU draw as read window with the same rule (section 5); gpu=2 forces `ct_snap` 1 so `ct_pick_locked` never picks a re-appeared buffer |
| 16 | ct_pick result: `fallback` (nothing complete), `unfinished` (acquire fence not signalled after the wait), `seq == 0` (no ring) | read of a frame SF may still be rendering | CPU `pick` (the CPU path has the same weakness today) |
| 17 | page counting `frame_change_pct` (3960), auto GC16 (3969-3978) | reads the client target through its own map; may rewrite `mod.mode = 4` (auto_gc16 2) | supported (independent; mode 4 -> CPU) |
| 18 | GPU shadow (`shadow_commit`, 4028 / 4096) | extra GPU draw into the single shadow output | not run in gpu=2 (live replaces it) |
| 19 | `take_preview` / `preview_commit_buffer` (4087; knob `preview`) | dumps the commit buffer | CPU `preview` while the budget > 0 |
| 20 | `g_last_update = *u` (4093) | the settled-GC16 helper re-sends `g_last_update` and falls back to its fd when its own colour pass fails (4126, 4148) | the live output fd is kept alive for the process life, so a re-send is always valid |
| 21 | `use_mod` / `rewritten` / `regal` / `dith` (4085) | choose between `orig` and `mod` | live sets `colored` semantics (u = &mod, mod.fd = GPU fd) |
| 22 | pen ink paths (`color_apply` 2207, ink_commit, settle) | own destination buffers, never `g_craw`/`g_cproc`; `color_apply` already invalidates `g_craw_valid` on a table rebuild (2215) | untouched (they do not go through hook_mtk_commit's colour block) |
| 23 | ioctl result (4090) | | GPU-fed commit with `ret != 0`: redo on the CPU, disable live (section 8) |

Qualifying commit (all must hold): gpu = 2, live not dead, final mode in the live set, !smooth, text = 0, no split path, 3D table, update is the
plain full-frame `mod.format != 0 && mod.fd >= 0 && mod.fd != ct_fd` case, no preview, no geometry knobs, `pixel_interp` != 1 (or var 2),
ring-tracked pick (`seq != 0`), not `fallback`, not `unfinished`, client target 2480x1860 RGBA/RGBX with stride = width = the update's stride,
output buffers allocated with matching pitch, state ARMED (section 7).

### Share of logged commits that would qualify
`perf1` lines of the lab6 / lab5 device runs (`research/phase-d/ct-tear-20261208/runs/20261208-005602/c*.log` and
`research/phase-d/lab5-20261208/runs/20261208-001237/*.log` without `*.full.log`): 5181 colour commits. By mode: 0xb2 5080 (98.1 %), 0xb4 (Regal
180) 76, 0xb1 (177) 7, 4 (GC16) 11, 0x10 7; no 0xb3 in these runs. All 5080 0xb2 commits had text = 0, no retetra, colour state ok. The baseline
props of the runs: vivid_fast 1, ok_sat 60, gamut 1, lut_interp 1, con_b6 1, pixel_interp 2, smooth 1 (only 177/180), text 0: the 3D table is
active in the fast modes. The nav-strip and keyboard-area commits are logged only at a limited rate; the two keyboard cells (kb_base, kb_w0:
256 of the 5080 0xb2 commits) are mostly keyboard-area-only commits, so a conservative count is 4824 / 5181 = 93 %; the drag cells
(c1..c4b, b1..b4, sw*) are ~100 % qualifying except the 3-6 scroll-end commits per cell. Typing with the keyboard up (s3: 139 commits) is
~0 % (keyboard-area commits). The first three qualifying commits after switching live on go through the CPU path (self-test).

## 2. Where the update struct gets its buffer (identical assumptions)

CPU path: `mod.fd = out_fd` (lab6 4014) after `color_apply_inc` returned the rotating ION buffer `k.fd` (2200), `stride`/`height`/`format` are
the vendor's own (`mod = *orig` 3750; pixels per row = `mod.stride`, bytes per row = `mod.stride * 4`, byte order R,G,B,A in memory, the 3D
table entries and `conv_lookup` write A = 0xff, 2480x1860 = 18451200 bytes). The raw-client-target path (`mod.fd = ct_fd`, 4016) already hands a
gralloc_extra dma-buf (`gralloc_extra_query(h, 1)`, set in `hook_setClientTarget`) to the kernel, so the kernel is known to accept SF's
gralloc allocations. Live uses exactly the same field: `mod.fd = <gralloc_extra ion fd of the GPU output AHardwareBuffer>`; nothing else of
the struct changes. The buffer pitch is checked at allocation: `AHardwareBuffer_describe` stride must equal 2480 px (9920 B/row, no padding,
established in lab5) and the fd's `lseek(SEEK_END)` size must be >= 2480*1860*4; otherwise live is disabled before anything is armed.

Byte order / rows: the shader writes `vec4(rgb, 1.0)` to an RGBA8888 FBO = bytes R,G,B,A. Row y of the FBO texture is memory row y and the
shader reads source texel `gl_FragCoord.xy` (same y), so there is no flip; the shadow compare proved byte and row equivalence for
variant 0 (nearest, exact) over 1111 commits (lab6 run). The self-test (section 7) re-proves it on this very process before any buffer goes to the kernel.

## 3. Output buffers (3 rotating, like COUT_N)

Three AHardwareBuffers (RGBA8888, 2480x1860, usage CPU_READ_OFTEN | GPU_FRAMEBUFFER | GPU_SAMPLED | COMPOSER_OVERLAY, falling back to
without COMPOSER_OVERLAY if the allocator refuses), each with its own EGLImage -> texture -> FBO, created on the GPU thread by one extra job
(`OP_LOUT`), once, when the self-test starts. The dma-buf fd of each is read once on the commit thread (`gralloc_extra_query(handle, 1)`):
a BORROWED fd owned by the handle's gralloc state (as the ring's fds); never closed or dup'ed by the shim. The three buffers are never
released while the process lives (also not when the knob goes back to 0), so the fd stays valid for the kernel, for `g_last_update` and for the
helper's re-send. Rotation index `g_lout_next`, `g_lout_last` = the buffer last handed to the kernel. A buffer is redrawn only after two others
were used since (>= 3 live commits), the same assumption as the CPU path (kernel may still read the previous one). Draw order: `glInvalidateFramebuffer`
(no tile load), draw, `glFlush`, `glFinish` (default; `gpu_sync` 1 = EGL fence + wait, no difference measured) - the frame is complete before the ioctl.
The fd table is checked once at arming (open fds before/after logged; per-frame paths open none).

## 4. Cache coherence between the paths (state machine)

CPU state: `g_craw` (raw copy of what was converted), `g_cproc` (= convert(g_craw) row by row), `g_crowseq[y]` (pass that last changed row y),
`g_crowtet[y]` (row converted with tetra), `g_cchg[y]` (marks, text and ct_snap scan), `g_cseq` (pass counter), and per COUT buffer k the tag
`k.synced`. Invariants (comment at 1445): `g_cproc == convert(g_craw)`; buffer k == `g_cproc` for every row with `g_crowseq[y] <= k.synced`.

A GPU commit writes none of these. Therefore, formally the invariants still hold after any number of GPU commits: the CPU caches are a
consistent picture of an OLD frame, and the next incremental pass would diff the new client target against `g_craw`, convert the rows that
differ, stamp them with a new `g_cseq` and copy to the next buffer every row newer than that buffer's tag - correct. The requirement is
nevertheless a stricter rule, implemented as the default:

```
 CPU_VALID --(GPU commit sent)--> CPU_STALE --(next color_apply_inc, any caller, completes)--> CPU_VALID
```
* On every GPU commit actually handed to the kernel, `lv_invalidate_cpu_caches()` (under `g_map_lock`) sets `g_craw_valid = false`,
  `g_csm_valid = false` and `g_lv_dirty = true`.
* `color_apply_inc` computes `force = !g_craw_valid || rebuilt || g_lv_dirty` (the one added condition; `g_lv_dirty` is always false with
  gpu != 2, so gpu = 0 / 1 behave exactly as before) and clears `g_lv_dirty` only after the early returns (cout_prepare / map failure leave
  it set), so a pass that fails leaves the next pass forced as well.
* A forced pass (`force`) scans/converts/copies EVERY row: `inc_rows_plain` (`j->force ||` 1497), the text branch (1527), `inc_scan` / marked
  convert (1592, 1619) and the smoothing step (`!g_csm_valid` -> all rows, 2171-2175) all stamp every row with the new `g_cseq`. Every row of
  `g_crowseq` is then `> k.synced` for ALL three COUT buffers (each `synced` was set at an older pass, 2186), so each of the three
  buffers receives a full copy-out the first time it is used (the pass that forced uses buffer A and copies all rows; B and C copy all rows on
  their next use because every row's stamp is newer than their tag). No per-buffer bookkeeping is needed and the rotation index is untouched:
  stale rows cannot leak because the tag comparison is against a stamp that is newer than every tag. `g_crowtet` is rewritten for every row
  by the same pass (`j->tetra && g_use3d`, 1503).
* The kill switch (gpu 0 / 1 mid-run) needs no action: the invalidation already happened at the last GPU commit; the next CPU commit is the forced pass.
* `recommit` (settled GC16, scroll_clean 2, wake, IME clean-up) is "any caller": its `color_apply_inc` takes the forced pass. If it fails
  it re-sends `g_last_update.fd` (= the last GPU output), which is a complete frame.

Cost of the one full pass: from the logs, a forced 0xb2 pass (`full=1`, 41 samples) median 24.4 ms vs 19.2 ms for an incremental one (p90 29.9);
the settled retetra pass converts all 1860 rows in 18-19 ms. At the end of a scroll the cleanup commit comes anyway: with the owner's baseline
(smooth 1) the first 177/180 commit after the scroll is ALREADY a forced pass (smoothing toggle 2056; those Regal commits take 130-160 ms
today), so live adds nothing there; with smooth 0 it adds ~5 ms to one commit per scroll. `scroll_clean 1` (GC16 by the helper) /
`scroll_clean 2` run `recommit` -> `color_apply_inc` after that and already convert all rows with tetra (retetra), so they also pay no extra.
The vendor's own scroll-end GC16 commit (mode 4) is a normal CPU commit. The next 2 CPU commits after the forced one copy all rows into
their buffer (an 18 MB memcpy, ~4 ms) - it is the same cost a mode switch pays today.

Host test (section 10, `state_test`): drives the REAL `color_apply_inc` of the shim source with sequences that alternate "GPU commits" (caches
untouched except `lv_invalidate_cpu_caches()`) and CPU commits, and requires every CPU commit's output buffer to equal a from-scratch full
conversion; it also runs the same sequences without the forced pass to confirm the formal argument (the invariants hold anyway), so the
forced pass is belt and braces, not a patch for a known leak.

## 5. Frame consistency (the validated rule)

Rule from the ct_snap design (ct-tear DESIGN.md): a read of ring entry s is safe at the END of the read window iff `newest - s <= 1` and the picked
buffer's inode did not re-appear in a newer ring entry (`ct_validate_locked`, distance limit 0 with fewer than 3 distinct buffers). The GPU
draw+finish is the read window. Sequence: `ct_pick` (hook, unchanged; with ct_snap forced on it already skips re-appeared buffers) ->
draw+finish -> `ct_validate_locked(pk.seq, pk.ino)` under `g_lock` -> if not OK: `ct_pick(50)`, if it returns a NEWER complete entry (not
`fallback`, not `unfinished`) redraw into the same output buffer (the kernel does not own it yet), at most 2 retries (counted); otherwise (or after 2
retries) the commit goes to the CPU path (`unvalidated`). Lock order: `g_commit_lock` (held by the hook) -> `g_map_lock` (table copy, cache
invalidation) and `g_lock` (ring); `g_lock` is never held while taking `g_map_lock` or waiting on the GPU thread; the GPU thread takes none
of them (only `g_mx` for the hand-off).

## 6. Variant

Default live variant = `gpu_var` 1 (hardware trilinear, p50 7.2-7.7 ms in lab5/6); read as default 1 when gpu = 2 (the shadow default stays 0). 0 = nearest
(exact CPU equivalent, ~10.7 ms), 2 = tetra (~14 ms). Because production applies tetrahedral "Blend" only on settled frames (CPU, pixel_interp 2, retetra)
and the moving frames are nearest, live changes the look while moving from nearest to trilinear (smoother gradients, slightly different
dithering-free tonal steps at table cell boundaries). Trilinear is not tetra either: differences vs the CPU tetra are small but nonzero (the
self-test logs mean/max). **The owner must judge this by eye** (compare gpu=0 vs gpu=2 gpu_var 1 vs gpu_var 0 during a drag).

## 7. Safety net

Live state (`g_lv_state`): INIT (0) -> ARMING (1) -> ARMED (2); DEAD (3) for the process. gpu != 2 resets INIT/ARMING/ARMED to INIT (re-arming runs
the self-test again; DEAD stays).

### 7.1 First-use self-test (before any GPU buffer reaches the kernel)
During ARMING, qualifying commits go through the CPU path exactly as today and are sent to the panel; AFTER the ioctl (like shadow when=0, still
under `g_commit_lock`) the self-test runs on the same client target (`ct_fd`, `ct_pk` as finally read): draw variant 0 (nearest) into output buffer
0 (this also creates the 3 output buffers and gets their fds, and compiles the shader), lock the output buffer for CPU read, take 64 sample rows
(`y_i = i*(H-1)/63`, full width), read the same rows from the client target through the shim's own mapping (`dma-buf sync` start/end read) and
convert them with the CPU nearest function (`conv_lookup(..., false)`, independent of `g_cproc`), require **exact equality** of every byte, then run
`ct_validate_locked`: only when it validates (no re-render during draw + compare) the test counts (3 successes = armed, knob `gpu_selftest`, default 3,
clamped 1..10). A mismatch on a validated frame -> live DEAD (log the evidence: row, x, cpu/gpu words, seq/ino/dist), shadow/CPU continue. An unvalidated
test does not count (up to 20 attempts, then DEAD "selftest never validated"). The first successful test also draws the production variant once into
buffer 1 (compiles that shader outside the live path; vs. the CPU nearest and tetra rows: logs max/mean difference; a GROSS mismatch (mean abs
difference > 12 levels vs both) -> DEAD).
### 7.2 Kernel acceptance
`ret = real_mtk_commit(u)`; for a GPU-fed commit with `ret != 0`: one log line, live DEAD, and the commit is REDONE through the CPU path in the same
hook (forced pass, `mod.fd` = the CPU buffer, second `real_mtk_commit`), so the panel always gets a valid update. The first 8 live commits also log
the return value, the ioctl time and the dmesg hint.
### 7.3 Errors
Any GL/EGL failure, timeout of the GPU job (existing scheme: 200 ms, first frames 2 s), wrap-ladder failure -> `gpush::disable()` (hard: DEAD for the
process) and the commit goes through the CPU path; failed validation after the retries, bad geometry/format, fence unfinished -> CPU for that commit only
(soft, counted). The CPU path after a failed live attempt is a forced pass only if a GPU commit was already sent (flag `g_lv_dirty`); a draw that
was never sent leaves the caches valid.
### 7.4 Kill switch
gpu 0 or 1 at the next commit: live leaves cleanly (state INIT), the caches are already marked stale (section 4), the next CPU commit is a forced full pass.
`stop()` (gpu 0) flushes the EGLImage cache but never frees the output buffers.
### 7.5 gpu = 0
`refresh_knobs` reads one more knob only when `g_gpu != 0`; the hook adds `g_gpu == 2` branches and `color_apply_inc` adds `|| g_lv_dirty` (never true with
gpu != 2). Nothing runs at boot (no thread, no EGL, no allocation, no property write); everything starts at the first commit with gpu = 2. The host
tests (goldens, state_test) and the inspection list in section 11 show the code path with gpu = 0 is as before.
### 7.6 Read-back check (`gpu_verify`, default 8)
For the first N live commits, after `glFinish` and the validation and BEFORE the ioctl, the output buffer is locked on the CPU and the 64 sample rows are compared
with the CPU conversion of the same rows of the client target (variant 0: exact, else tolerance: log max/mean difference vs nearest and vs tetra, fail only on
the gross rule above). This proves what is in the buffer memory - the memory the kernel maps - is right, before the kernel sees it. A failure sends the commit
through the CPU and disables live. 0 = no checks. N verified frames cost ~3-6 ms each.
### 7.7 Residual risk the shim cannot see (kernel side)
(a) the kernel driver might refuse the gralloc fd (return code observed; the raw path already feeds it SF's gralloc dma-bufs, so unlikely);
(b) cache coherency of a GPU-written buffer that the kernel reads through a CACHED CPU mapping without `dma_buf_begin_cpu_access` (stale lines from an
earlier read of the same buffer would show an old frame; the CPU path flushes with `DMA_BUF_SYNC_END|WRITE`; the raw SF path has the same exposure and works);
(c) the panel showing something the shim cannot verify (colour, tearing, flicker). Device test: dmesg of the e-ink driver after each step, return codes in the
log, and the owner's eyes on the panel (a screenshot is useless: it shows the client target, not what the kernel read). A repeating pattern of an
"older" frame at the scroll end or in alternating buffers would be the coherency signature (see TEST-PLAN.md).

## 8. Instrumentation
Per commit (perf >= 2) `perf1-live path=gpu-live|cpu-fallback(reason)|cpu ...` with draw ms, wrap us, validation result, retries, buffer index, total colour/live time, ioctl ret.
Every 60 colour commits with gpu = 2: `perf live n=60 ...`: share of commits on the GPU, fallback reason histogram, draw time mean/p50/max, retries, unvalidated, forced
full CPU passes and their cost (mean/max ms), self-test / verify counters, open fds. State changes (arming, armed, dead, left) are always logged.

## 9. Not in v1 (follow-ups, one sentence each)
* GPU text enhancement: the 3x3 neutral-gated filter is a fragment-shader candidate, but it needs bit-exact fixed-point parity with `te_row`, so it is a separate stage.
* GPU Floyd-Steinberg (smooth): error diffusion is sequential per strip; it needs a compute/ping-pong strip design and the "keep unchanged pixels" cache.
* Moving the pass to `presentDisplay` time: starting the draw when SF queues the frame (before the vendor's processImage) would hide the 7 ms, but changes the thread/lock structure.
* Damage / scissor optimisation: drawing only the changed rows needs reliable damage (SF's is unreliable for static layers) or a GPU row hash.
* Tetra Blend on the GPU for settled frames, the 177/180 quality modes and GC16/retetra (`gpu_modes` 1 only enables the plain 177/180 commits).
* Zero-copy of the commit through a persistent output fd cache keyed by the kernel's release (instead of fixed 3-buffer rotation).

## 10. Tests (host)
test_port_vs_golden, test_lutfile_goldens, test_colorv2_patch (scratch copy of the harness), the ct_snap equivalence test (`snap_test`), and the new `state_test`:
the real `color_apply_inc` + COUT rotation on host with file-backed fds; sequences of commits where each frame is "GPU-handled" (`lv_invalidate_cpu_caches()` and no CPU work)
or CPU-handled, with adversarial frames (a few rows changed, identical frames, return to an earlier frame, all rows, edge rows); every CPU-handled commit's buffer
must be byte-identical to a from-scratch conversion for all three buffers, nearest and tetra, ct_snap 0 and 1, text 0 and 40, smooth on/off.

## 11. Self-review checklist (done after the implementation; see the final report)
Races commit thread vs GPU thread (job hand-off, abandoned job after a timeout, `g_jobmem`), lifetime of output buffers (never freed), lock order, every early return of the live
branch (state consistent, `g_lv_dirty` only set when a frame was handed to the kernel), no GPU-fed commit without ARMED.

## 12. Lab7 line map
Lines in work/shim/hwcshim.cpp (source sha256 598a64a1...):
- 2017-2018 lv_invalidate_cpu_caches; 2066 forced pass (g_lv_dirty) in color_apply_inc
- 3172 op_lout (3 output AHBs); 3607 ensure_init; 3632 draw_frame
- 3803-4014 live state machine: states 3803, reasons 3804, lv_dead 3817, lv_leave 3823, lv_qualify 3842, lv_alloc_outputs 3857 (fd via gralloc_extra_query, 3867), lv_compare 3882, lv_judge 3922, lv_note 3937, lv_frame 3969, lv_after 4006, lv_selftest 4014
- hook_mtk_commit: kill switch 4346; qualify 4353; GPU fd hand-off `mod.fd = out_fd` 4363 (update struct goes to the kernel via real_mtk_commit); ioctl result check lv_after 4460 and kernel-reject CPU redo 4464
Notes: self-test try limit is 20 + gpu_selftest; the live summary prints every 60 gpu=2 colour commits regardless of perf.
Host tests: state_test and extract_apply.py are in host-test/. ASan run of state_test: exit 0, RESULT ok.
