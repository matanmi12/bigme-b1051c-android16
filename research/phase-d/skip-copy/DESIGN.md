# skip_copy: dropping the vendor's 18 MB frame copy (design, 2026-11-28, host only)

Status: design + patch only. Nothing was run on the tablet. The patch is `skip-copy.patch` next to this file.
Base file: `work/shim/hwcshim.cpp`, sha256 `a52f965094e5950d55d50f9621dc85e6173bdf05b5ce2fc075acec71b7f9df02` (3963 lines, not modified).
Vendor binary: `work/vendor_files/lib64/hw/hwcomposer.mt6877.so`, BuildID `bdef0c8d90fec30662441f364f4f06b7`
(verified with pyelftools: `OverlayEngine::processImage` = 0xa4058, size 4760, ends 0xa52f0).
Evidence: `research/phase-d/pen/hwc/ann/OverlayEngine_processImage_a4058.ann`, `DrmDevice_triggerEinkCommit_f5d38.ann`,
`OverlayEngine_triggerEink_a5d78.ann`, `HWC-COMMIT-POLICY.md` s.1-4, `research/phase-d/fps-budget-2026-11-28.md`.

## 1. What the copy is and who reads it

processImage (x24 = OverlayEngine, x19 = CommitInfo, x23 = OverlayPortParam, x21 = the port fd `param+0x78` ion-mmapped
at 0xa42f0, x20 = frame bytes = `[gb+0x4c] * [gb+0x50] * 4` = 18,451,200 B; gb = `*(param+0x178)`). It runs on the
OverlayEngine thread: sync_wait on the CT fence (0xa4378), optional memcmp, one copy, then triggerEink ->
`DrmDevice::triggerEinkCommit` (reads `ci+0x90` = CommitBuffer, `[CommitBuffer+0x18]` = fd) -> `mtk_commit` (our GOT hook).

Three frame-sized `bl memcpy` (PLT 0x1271b0) and one `bl memcmp` (PLT 0x128f80) sit inside processImage:

| site (call / return) | path | dst | role of the dst |
|---|---|---|---|
| 0xa4acc / 0xa4ad0 | `ci+0x8a`==0 (no vendor HD-256 smoothing), format `ci+0x54` != 0 (our case: logs show format=2 on 407 of 407 commits) | the idle CommitBuffer x23 (`ci+0x90`) | (a) the buffer handed to the kernel in the vendor design; (b) becomes `x24+0x618`, the reference of the next memcmp |
| 0xa48dc / 0xa48e0 | `ci+0x8a`!=0 (set by the vendor for HD 177 with dither 4, 0xf0384) | `x24+0x608` (scratch GraphicBuffer) | only the memcmp reference (`x24+0x618 = x24+0x608`); imageSmoothing (0xa4788) fills the commit buffer |
| 0xa51c4 / 0xa51c8 | format == 0 (CPU gray8 path, never seen on this build) | `x24+0x608` | feeds `convertToGray`; NOT touched by the patch |
| memcmp 0xa4574 | `ci+0x8b`!=0 and `x24+0x530`==0 | `x24+0x618` (previous frame) vs the port src | "skip same frame": equal -> returns 0, no commit (log "skip same frame") |

The other `memcpy` calls in triggerEink (0xa60e8) and loopHandlerEink (0xa7b0c) copy a `vector<28 B>` (size/28 math at
0xa60cc), unrelated.

**Does the kernel read the copy's destination? Not on this build, as long as the shim rewrites the fd.**
`hook_mtk_commit` (hwcshim.cpp 2181-2191) with `commit_use_ct` (default 1) and `ct_fd >= 0` ends in either
`mod.fd = out_fd` (own COUT dma-buf, colour pass) or `mod.fd = ct_fd` (SF's client target). The vendor's `orig->fd` is
never committed. Every other writer of the panel is shim code using our buffers too: `recommit` (re-sends `g_last_update`,
whose fd is ours/ct, after re-running the pass on the newest ct), standby (own ION buffer), pen (`ink_prepare` copies
`g_last_update.fd`, i.e. ours). **The vendor buffer IS what the kernel would read in exactly two situations**:
`commit_use_ct=0` (the debug baseline, the 4x-tiled picture) and `ct_fd < 0` (before the first setClientTarget). The patch
treats both as an anomaly (s.5, belt).

Other consumers of the vendor copy, all checked:
- the same-frame memcmp: the only reader of `x24+0x618` content. It must be off while copies are skipped (s.4); a stale
  reference could match a later frame and drop it -> stale picture.
- the Regal `skip_same` crash guard (hook_processImage): already clears `ci+0x8b` when the port fd is smaller than the
  GraphicBuffer (vendor ionMMap fails). With the compare off nothing changes there; when the mmap failed the vendor drops
  the frame at 0xa4480 (`cbz w25`) before any copy. The patch does not enter on a `guarded` frame.
- `checkLayersAndSetCommitInfo` / the dirty policy use damage rects and layer state, not pixels (HWC-COMMIT-POLICY s.1.3).
- delayed clean: `x24+0x530` set (0xa6350) makes processImage bypass the compare on purpose (a re-send of the same frame);
  `ci+0x80` != 0 is the clean flag. Both are "forced re-send": the patch never skips nor drops those.
- vendor debug dumps of the commit buffer (not used on the tablet) would show stale data. Ignored.

## 2. Identifying the right memcpy at runtime (zero false positives)

`hook_memcpy` exists already (GOT hook on the real HWC only, installed with `perf`). Gates, all must hold:
1. `n >= 1 MiB` (first test, so small copies pay nothing);
2. `t_sc.armed` and `n == t_sc.bytes`: a per-thread record set by `hook_processImage` on entry (computed exactly as
   `port_fd_mappable` does) and cleared when real processImage returns; only memcpy calls made by the thread inside
   processImage, of exactly its frame size, qualify (other threads: `t_sc` is zero);
3. `__builtin_return_address(0) == (uintptr_t)real_processImage + 0xa78` (site a) or `+ 0x888` (site b): exact call sites;
4. at install time the word before each of those two addresses must be an AArch64 `bl` (`insn >> 26 == 0x25`), else the hook
   is not installed. The feature also needs `g_b1051c_ok` (BuildID bdef0c8d) at `shim_open`, the same gate as the existing
   processImage guard. `real_processImage` comes from dlsym (exported symbol), so ASLR does not matter.

A second copy inside one processImage call (`t_sc.sites > 1`) kills the feature (the model of the function is wrong).

## 3. When skipping is safe (all decided in `hook_processImage`, integer tests only)

- knob `skip_copy` > 0, not killed, hooks installed (latched non-zero at composer start);
- `commit_use_ct` and a client target known (`g_last_ct_fd` or `g_ct_ion_fd` >= 0);
- the previous vendor commit went through the colour pass (`g_sc_color_ok`): that pass answers "did anything change" (s.4).
  So colour off, or Fast modes with `vivid_fast 0` and no curves/levels (they commit `ct_fd` raw), get no benefit;
- `ci+0x8b` was set (the vendor would compare), `x24+0x530`==0, `ci+0x80`==0, format `ci+0x54` != 0;
- not the guarded (unmappable port fd) frame.

Not conditioned, and why that is fine: GC16 / recommit / standby / pen / boot never run through processImage (they call
`real_mtk_commit` themselves with our or ct buffers); a vendor mode-4 commit is a forced re-send (`ci+0x80` / 0x530). If colour
turns out inactive at commit time the right picture still goes out (`ct_fd`); only that frame's same-frame saving is lost.

First frame after enabling: the vendor reference is valid, so skipping may start at once, but only after one coloured commit.
After a table rebuild: `color_apply_inc` converts every row (`force`), so `rows != 0`: never dropped, no special case.
After turning off (or a kill): the first processImage that copies again runs with `ci+0x8b` cleared (the reference is stale)
and `g_sc_ref_stale` resets when a site copy really runs. The other two CommitBuffers stay stale; harmless while the fd is
replaced, which is why the belt below is sticky for the composer's life.

## 4. Same-frame / no-change handling

Vendor today: identical consecutive client targets -> processImage returns 0, no commit (about 13 % of the compares in the
1680-commit drag set: memcmp cnt 2781 vs memcpy cnt 2406 in `research/phase-c/20261128-fps-budget/s1_analysis.txt`). With
`ci+0x8b` cleared the vendor commits every frame, so the shim owns it: `color_apply_inc` already diffs each row against
`g_craw` and returns `rows`. `hook_mtk_commit` drops the commit (returns 0, like the pen hold: vendor state flow unchanged) when
ALL of: `rows == 0`, `colored`, frame flagged `dedupe` (vendor compare off, not a forced re-send), full-area plain commit (no
nav strip, keyboard area or split, video), mode != 4, same mode and dither as the last such commit, **no other panel update
since** (reference = `g_ct.eink_update` after that commit; every ioctl counts: helper GC16, ink, standby), and the picked
client target is the newest ring entry. Any other update merely means the next identical frame is committed once (harmless:
the vendor would have dropped it). Conservative, never stale.

KOReader-style CPU frames with 0 rects: `full_damage` (hook_setLayerSurfaceDamage, line 3576) turns 0 rects into the full crop so
the policy passes. If KOReader re-posts identical pixels, today the vendor drops it at 0xa4574; we drop it after the pass: same
result. A real change (even 1 row) has `rows > 0`. `gc16_req` is independent (helper `recommit`, own colour pass; the ioctl
counter invalidates the reference). Mode switches with identical pixels (scroll end 178 -> 177/180, Regal force) differ in mode,
so they are committed. Partial commits (nav/ime) advance `g_craw` for the whole screen as today; the patch never drops across them.

Cost of owning it (honest): the vendor's duplicate test ran on the OTHER thread in parallel (0.3 ms when different, up to
~7 ms when equal); ours runs on the commit thread, which IS the bottleneck (colour 16.5 + ioctl 9.6 ms). A 0-row pass reads
18 MB of client target and 18 MB of `g_craw` (estimate 5-8 ms, unmeasured). With about 0.2 duplicates per commit in a drag
that is +1-1.5 ms per commit (4-6 %), so skip_copy could slightly LOWER the drag commit rate. v2 idea, not in the patch: an
O(1) test first (no new setClientTarget since the last pass: `g_ct_seq`, same ring fd = same picture, as SF cannot draw into a
presented buffer).

## 5. The patch (`skip-copy.patch`, +175/-17, one file)

Apply: `cd work/shim && patch -p3 hwcshim.cpp < ../../research/phase-d/skip-copy/skip-copy.patch`. `patch --dry-run` on a temp
copy of the file with the recorded hash: clean, and the result is identical to the edited file. Compiled with the exact build.sh
flags (NDK 26.3.11579264, API 30, -Wall -Wextra): 0 warnings, same DT_NEEDED, emulated TLS as the existing `thread_local`.
- knob `vendor.debug.hwc.shim.skip_copy`: 0 default = no behaviour change and NO extra GOT slot (latched at `shim_open` by
  `skip_copy > 0 && g_b1051c_ok`; with perf the trio memcpy/memcmp/sync_wait as before, with only skip_copy the memcpy slot
  alone). 1 = skip + drop same frames, 2 = skip, never drop (A/B). Default-off cost: one extra property read per commit.
- `hook_processImage` decides skip / clears `ci+0x8b` / restores it afterwards; `hook_memcpy` skips at the two sites;
  `hook_mtk_commit` consumes the per-thread frame record at entry, runs belt + drop after the colour pass, records the
  same-frame reference after the ioctl and `g_sc_color_ok` for the next frame.
- counters (atomics, lifetime): skipped / performed / dropped / kills in the `perf n=60` line (` skipcopy=S/P/D kill=K`) and in
  `dumpsys SurfaceFlinger` (`[hwcshim] skip_copy:` line with hooks and knob).
- kill switch: any of {a second frame copy in one processImage; a commit that would carry a vendor buffer once a copy was ever
  skipped (no client target / commit_use_ct 0): that commit is dropped, never sent; a kernel error on a commit after a skipped
  copy} -> `sc_kill`: skipping off at once, one LOGW, off until the knob value CHANGES (1 -> 0 -> 1). After any skip in a
  composer's life, `commit_use_ct 0` needs a composer restart (stale vendor buffers).
- not done on purpose: skipping imageSmoothing too (its output is dead as well, but it keeps vendor state `x24+0x620`; a
  separate, riskier experiment), the format-0 site, any change of production defaults.

## 6. Risks

1. Stale or black frame if an assumption of s.1 is wrong on a path not exercised. abhifx/Hibreak_S_BW_GSI reportedly got
   black/stale frames with a skipcopy alone; the survey doc `research/phase-d/survey-hibreak-community.md` does NOT mention it
   (only the project memory does), so the cause there is unverified. A plausible one: no fd swap there, so the kernel read the
   un-copied buffer. Here the swap makes the buffer dead and the belt catches the exceptions.
2. Bugs in the drop rule show as "the screen did not update until the next change": the main thing to test.
3. Commit-thread cost of owning the duplicate test (s.4): possibly a lower commit rate in duplicate-heavy loads.
4. The gain may be smaller than 0.4 core: 7.8 ms per copy x 1.43 copies per commit x 26 commits/s is ~0.3 core; the memory-bound
   colour pass may or may not speed up.
5. `t_sc` is per thread: if the commit ran on another thread than processImage nothing is ever dropped (safe but wasteful).
   The counters show it (dropped should be > 0 in a loop with duplicates).
6. Offsets are bound to BuildID bdef0c8d (gate + `bl` check); another firmware turns the feature off with a LOGW.
7. The 18 MB ionMMap/munmap of the source per call, the CT fence wait (4.7 ms) and imageSmoothing stay.

## 7. Device test plan (later; the owner approves each step; no partition writes)

> **SUPERSEDED 2026-12-06:** do not swap the shim in place (breaks panel GC16 refresh until reboot). Install via `magisk --install-module <zip>` + reboot.

Load the experimental shim with the in-place recipe from memory (`ctl.stop vendor.hwcomposer-2-3`, `cat` into the module
file, `ctl.start`, `ctl.restart surfaceflinger`); set `skip_copy` (and `perf 1`) BEFORE the composer starts so the hook
installs; note the production shim hash first. Rollback: put the production shim back the same way, or
`setprop vendor.debug.hwc.shim.skip_copy 0` (stops skipping at the next frame; the hook stays as a pass-through).

Measure in alternating A/B rounds, same load: 3 rounds x 6 drags of `input swipe 1500 1900 1500 700 3000` (list pane at x=1500):
1. composer CPU: `/proc/<composer pid>/stat` utime+stime before/after each round (baseline ~36 s per 18.3 s round), and
   `top -H` to see the OverlayEngine thread fall;
2. perf line: `color=` (smaller?), `cpy=` (count ~0 on skipped frames), `gap=` (vs 26.5 ms), `commit=`, ` skipcopy=S/P/D kill=K`
   (S tracks frames, D = duplicates dropped, K must stay 0);
3. commits per round (`eink_update` in dumpsys) vs baseline: must not fall by more than a few %; if D > 0 and the rate fell,
   that is the s.4 cost.

Scenarios: Settings drag in Fast and in Regal (Regal is panel-bound, ~5/s: expect neither gain nor harm); KOReader page turns
(plain, with a `gc16_req` bump, and a re-post of identical content: must still refresh when content changes and must not flash
extra); keyboard typing and a swipe trail (ime_only / ime_split frames are never dropped); pen strokes with settle (hold and
replay); sleep/wake with the standby picture and the first frame after wake (must repaint: the ioctl-count reference makes it
commit); a video in `video_mode`; a colour-knob change from E-Ink Control on an idle screen (table rebuild, full repaint
expected); `scroll_clean 2` at the end of a scroll; the first frames after a composer restart.

Stale / black detection: after each scenario compare `screencap -p` with the panel (photo), or better the last committed buffer
(`dumpsys SurfaceFlinger` fd + the shim `preview` knob) with `screencap` of the same instant. Automated variant: drag, stop, wait
1 s, `screencap`; bump `gc16_req`, `screencap` again; any visible difference between the settled panel and the screencap =
stale. Watch logcat for `skip_copy: KILLED`, `skip_copy: same frame ... dropped`, `full refresh ... skipped`, and the vendor's
`can not find idle commit buffer`. Run once with `skip_copy 2`: a stale frame only in mode 1 blames the drop rule, in both the
copy skip.

## 8. Recommendation: conditional GO for a short, owner-supervised experiment; NO-GO as a default

For: the vendor copy's destination is dead on this build (our fd always replaces it); the patch is OFF by default, installs
nothing unless asked, is gated by BuildID plus a code check, and fails safe (kill switch, belt).
Against: the saving is CPU/battery only (the copy is on the non-critical thread), at most ~0.3-0.4 core while moving and nothing
idle or in Regal; the shim takes over duplicate detection on the critical thread (possible small rate loss); correctness now
rests on our `rows == 0` rule, which fails visibly (a missing update). Run the s.7 A/B first; adopt only if composer CPU drops by
>= 0.25 core with `gap` no worse than +1 ms and zero stale frames over the scenario list; otherwise keep the knob parked. The
patch is not in any shipped build.
