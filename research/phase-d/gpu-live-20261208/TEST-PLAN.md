# GPU live mode, device test plan (module 0.1.61-lab7), morning of 2026-12-09

NOT run by its author (the tablet was not connected). Read DESIGN.md first. Everything is set at run time as root; the knobs are never set persistently
and nothing runs at boot. Sections marked **OWNER** need your eyes on the panel (a screenshot is useless: it shows SurfaceFlinger's client target, not
what the kernel read from our buffer).

Build under test
- zip: `work/module/test/b1051c-eink-compat-v0.1.61-lab7.zip` (sha256 8b12b727...; production 0.1.61 zip with only `hwcomposer.mtk_common.so` and `module.prop` changed; version 0.1.61-lab7, no updateJson)
- shim source `work/shim/hwcshim.cpp` sha256 598a64a1..., stripped .so sha256 e239dbe1... (in the zip), unstripped `work/shim/out/lab7-20261208/hwcomposer.mtk_common.so`.
- The tablet runs 0.1.62 (or 0.1.63) now. The lab build REPLACES it for the test and production is reinstalled afterwards (step 10).
- Side effect of this build you will not notice but should know: the pen-ink state (332 KB) moved from `.data` to `.bss` (same initial values, built by the ink thread
  at start) to get under the 1 MB unstripped-size check; if the pen layer acts strangely in this build, say so - it is the only change outside gpu = 2 code.

Variables used below (adb as root):
```
SER=<serial>; A() { adb -s $SER shell "$@" | tr -d '\r'; }
SU() { local b; b=$(printf '%s' "$*" | base64 | tr -d '\n'); adb -s $SER shell "su -c 'echo $b | base64 -d | sh'" | tr -d '\r'; }
P=vendor.debug.hwc.shim
composer_pid() { A "pidof android.hardware.graphics.composer@2.3-service 2>/dev/null || pgrep -f composer@2"; }
```
Drag source for every A/B step: the raw-evdev stroke generator of `research/phase-d/perf-rows-20261207/capture.sh` (`mk_drag`: sendevent on the pt_mt node,
Settings pane x = 1500, y 1900 <-> 700, 41 steps per stroke, empty frame = finger up; check `vendor.xrz.is_scrolling` = 1 three seconds in). Open Settings on a long
scrolling page first. Use the same script, same page, same duration (25 s) for every cell.

## 0. Before flashing: what to write down (production, 0.1.62/0.1.63 installed)
`SU "getprop | grep -E 'hwc.shim|vendor.xrz'" > props-before.txt`; `composer_pid`; `A "ls -l /data/adb/modules/b1051c-eink-compat/system/vendor/lib64/hw/"`; the installed
`module.prop` version. Save `dmesg > dmesg-before.txt` (root). Charge >= 50 %.

## 1. Install
Magisk app -> Modules -> Install from storage -> the lab7 zip -> reboot. After boot: `SU "grep ^version /data/adb/modules/b1051c-eink-compat/module.prop"` = `0.1.61-lab7`;
`SU "sha256sum /data/adb/modules/b1051c-eink-compat/system/vendor/lib64/hw/hwcomposer.mtk_common.so"` starts e239dbe1. Wait ~2 minutes after boot. Note `composer_pid` = PID0 (it must be
the same at the end of every step; a change = the composer died: stop, collect `logcat -b crash`, tombstones).
`A "logcat -d | grep hwcshim | head -50"`: the shim must have loaded and logged its boot lines exactly as production. With gpu unset there must be NO line containing `gpu` anywhere in the log.

## 2. Baseline, gpu = 0 (the reference for the A/B)
```
SU "setprop $P.perf 2; setprop $P.ct_snap 1; setprop $P.scroll_wait_ms 0"
A "logcat -c"; <25 s raw-evdev drag>; A "logcat -d -v threadtime -s hwcshim:I" > base.log
```
Record: commits/s = count of `perf1 mode=` lines / 25; `gap=` median and p90 (us) of those lines; `color=` median; `ioctl=` median; composer cores = delta (utime + stime ticks of
`/proc/<composer pid>/stat`, fields 14 + 15, 100 Hz) / (25 * 100) around the drag (also for `surfaceflinger`). Expected (lab6/0.1.62 runs): ~25 commits/s, gap ~36 ms, colour ~17-19 ms,
ioctl ~10 ms, composer ~1.8 cores. Repeat once (2 cells) to see the noise.
`perf live` lines and any `gpu live` line must NOT appear (gpu = 0).

## 3. Shadow sanity, gpu = 1 (unchanged code path, proves the refactor of the shared draw function)
`SU "setprop $P.gpu_var 0; setprop $P.gpu 1"`, drag 25 s, then `SU "setprop $P.gpu 0"`. Expect as in lab6: `gpu shadow: init ok ...`, `gpu cmp: var=0 ref=cpu-nearest (must be exact) ... differ=0`,
`gpu summary n=60 ...`. If a `differ>0` appears with `gpu cmp why` "GPU matches the CURRENT buffer content" it is the known buffer-reuse effect, not a lab7 problem. A DISABLED line or composer
restart here = stop and report (the shared function was broken by the refactor).

## 4. Arming, gpu = 2 (still nothing reaches the kernel from the GPU)
```
SU "setprop $P.perf 2; setprop $P.gpu_verify 8; setprop $P.gpu_var 1"     # gpu_var 1 is the default in live mode; stated for the log
A "logcat -c"; SU "setprop $P.gpu 2"; <start the raw-evdev drag>
```
Expected log lines, in this order (grep `gpu live\|gpu shadow\|DISABLED`):
1. `gpu live: arming: 3 validated self-test frames (variant 0 exact vs CPU nearest, 64 rows each), those commits are sent via the CPU path; live var=1 verify=8 modes=0`
2. `gpu shadow: init ok in ~200 ms: EGL 1.x ... GL renderer=Mali-G68 ...` (the init text still says "gpu shadow", it is shared) and `gpu shadow: open fds ...`
3. `gpu live: output 0: AHB 0x... fd=N (/dmabuf:... or anon_inode:dmabuf) ino=... size=18452480 stride=2480 px (9920 B/row)` for outputs 0, 1, 2, then
   `gpu live: 3 output buffers ready (open fds A -> B: only the borrowed gralloc fds, nothing dup'ed)` (B - A should be 0; the fds belong to the gralloc handles)
4. three lines `gpu live: selftest #1/#2/#3 var=0 rows=64 px=158720 exact_diff_vs_cpu_nearest=0 | vs nearest: max=0 mean=0.000 | vs tetra: max=.. mean=..` (px = 64 * 2480);
   `gpu live: self-test try K inconclusive` lines are fine (the frame was re-rendered, the test did not count) unless they never stop (then `self-test never validated` and live is dead).
5. `gpu live: variant-check #1 var=1 ...` (production variant compiled and compared, informational: mean vs nearest typically < 1 level)
6. `gpu live: ARMED after 3 validated self-tests (N tries): qualifying fast commits now go through the GPU, var=1`
During arming the panel gets the normal CPU frames: you should see no difference at all. **STOP and report** on: `self-test MISMATCH` / `self-test evidence` (the byte/row-order assumption
is wrong on this device: send the line, it names row, x, cpu and gpu words), `output N unusable`, `no dma-buf fd`, `DISABLED`, composer restart, `AHardwareBuffer_lock` failures.
If the drag stops producing qualifying commits (no `perf1-live path=cpu-fallback(arming)` lines) scroll longer; modes other than 0xb2 / 0xb3 never arm.

## 5. First live frames (gpu_verify 8) - OWNER watches the panel
Keep dragging. Lines to expect right after ARMED:
- `gpu live: verify #1 var=1 rows=64 px=158720 exact_diff_vs_cpu_nearest=N | vs nearest: max=.. mean=.. | vs tetra: max=.. mean=..` ... `#8` (these run BEFORE the kernel gets the buffer;
  var 1 differs from CPU nearest by design (trilinear): expect mean well under 2 levels, max maybe 30-70 at sharp table edges; the check fails only on mean > 12 against both references -> `GROSS difference`,
  live dies, the commit goes via CPU).
- `gpu live: frame #1 handed to the kernel: buffer 0 fd=N ret=0 ioctl=~10000 us (check dmesg of the e-ink driver)` ... #8 (buffers 0,1,2,0,1,2,..). **ret must be 0.**
- `perf1-live path=gpu-live state=2 buf=k draw_us=~7500 wrap_us=.. validated=1 retries=0 live_total_us=~10000` per commit; `perf live n=60 ...` every 60 commits.
After each of the steps below run `SU dmesg | tail -150` and `SU "dmesg | grep -i -E 'eink|epd|mtk_drm|dma[-_ ]buf|ion|iommu|smmu|fence|mali'" > dmesg-stepN.txt`, compare with
dmesg-before.txt: new lines about the e-ink update ioctl, dma-buf attach/map errors, iommu faults, `-EINVAL`, `-EFAULT` or timeouts = report them verbatim.
**OWNER, first 10-15 s of live dragging (look at the panel, not a screenshot):**
 a. is the picture the Settings page, correct (not garbage, not a shifted/older page, not black/white bands)?
 b. colours: same family as gpu = 0 (saturation, background cream, text black)? trilinear is expected to be slightly smoother in gradients, not different in hue or brightness.
 c. tearing: any horizontal seam in the middle of a scroll frame (top half one position, bottom half another)? The ring validation should make it zero; a seam = report with the time.
 d. flicker / ghost frames: does a previous frame reappear for one update? (an "older buffer" shown alternately = the kernel cache-coherency signature, residual risk (b) of DESIGN 7.7).
 e. speed: does the drag feel faster than gpu = 0?
 f. artefacts at the START (first live frame after the CPU frames) and at the END of the scroll (below).
If anything looks wrong: `SU "setprop $P.gpu 0"` at once (the next commit leaves live), note the time (logcat timestamp), continue with step 9 (restore).

## 6. A/B, same raw-evdev drag (the numbers)
Cells (25 s each, alternate to cancel drift; keep `perf 2`, `ct_snap 1`, `scroll_wait_ms 0`): A1 gpu=0, B1 gpu=2 (var 1), A2 gpu=0, B2 gpu=2, then B3 gpu=2 gpu_var 0 (exact nearest), B4 gpu_var 2.
For each: commits/s, `gap` median / p90, `color=` median (for gpu = 2 this is the whole live attempt), `ioctl=` median, composer cores (cpu ticks), sf cores, share of `path=gpu-live` in the
`perf live n=60` summaries (expect >= 90 % of the commits of the drag cells; the scroll-end commits and the first live commit after an app change are CPU), draw_us mean / p50 / max (expect 7-9 / 7.5 / <= 45 ms),
`validation retries` (lab6 CPU read: 14 % of commits retried once; the GPU window is shorter, expect fewer), `unvalidated` (must be ~0), the fallback histogram.
Success shape: gap ~26-30 ms instead of ~36 (commits/s ~33+), composer cores well below 1 instead of ~1.8, `forced full CPU passes` only at scroll ends with cost ~22-25 ms (24 ms median in the lab6 logs).
`open fds=` in the summaries must stay constant, composer RSS (`grep VmRSS /proc/<pid>/status`) must not grow between cells (expect +43 MB once at the first GPU use, ~+55 MB for the three output buffers at arming).

## 7. Scroll end - OWNER
After each live drag (the finger lifts): what the CPU path does next is the point of DESIGN section 4. Look for (1) a flash or half-updated page at the end (the first CPU commit after live is a
forced full pass; in the owner's baseline it converts everything anyway, since smoothing toggles); (2) rows of the old picture, colour bands or a mix of two pages in the final frame (stale-row leak:
the host test says impossible, the panel decides); (3) scroll_clean 1 (settled GC16) after a live scroll: one clean GC16 as before, no wrong picture; try `SU "setprop $P.scroll_clean 2"` once (frame again in the app's mode). In the log: `colour: ... rows=1860/1860 copied=1860` of the first
CPU commit after the drag and the `perf live` line `forced full CPU passes=N cost mean=..` (expect ~22-30 ms; Regal 180 commits with smoothing take 130-160 ms as before).

## 8. Fallback and kill-switch checks
- keyboard: focus a text field, type (the IME-area commits are `cpu(split)`), and swipe on the keyboard; the rest of the screen keeps working; `perf live` histogram shows `split`.
- app switch, Recents, shade pull (partial changes, nav strip: `split`), a video if available (mode 0xb3 via video_mode: allowed, check the picture), a Regal/HD page turn (modes 0xb4 / 0xb1 / GC16: `mode`).
- kill switch while dragging: `SU "setprop $P.gpu 0"` -> log `gpu live: left (gpu=0): CPU path again, the next CPU commit is a forced full pass`; picture stays correct. `setprop $P.gpu 2` again -> re-arming (3 new self-tests); `setprop $P.gpu 1` -> `left`, shadow runs.
- sleep / wake with gpu = 2 (power button): the sleep picture and the wake GC16 are CPU paths and must be unchanged; no `gpu live` error.
- 2 minutes idle with gpu = 2: no commits, no log lines, composer CPU ~0.

## 9. Abort criteria (stop the test, go to step 10, report)
composer pid changed / tombstone / `logcat -b crash`; `gpu live: DISABLED ...` (any reason; send the line, the commit already went via CPU so the panel is fine); `kernel-reject` (ret != 0) or kernel messages in dmesg
about the update; any picture defect in 5 / 7 (garbage, older frame, tearing seam, colour bands); gap or commits/s WORSE than gpu = 0 (tell the owner, not a defect of safety); `open fds` growing; composer RSS growing steadily;
`unvalidated` > 5 % (then the validation window assumption is wrong).

## 10. Restore
1. `SU "setprop $P.gpu 0; setprop $P.gpu_var ''; setprop $P.gpu_verify ''; setprop $P.perf 0"` (and restore anything else you changed from props-before.txt; `ct_snap` / `scroll_wait_ms` back to what it was). Check the log shows `left`.
2. Magisk: install the production zip (`work/module/b1051c-eink-compat-v0.1.63.zip`, or the 0.1.62 you had) and reboot. Verify `module.prop` version and the .so sha256 against the production zip.
3. `composer_pid` stable; a normal minute of use; `getprop | grep hwc.shim` against props-before.txt.
Nothing in this test writes a partition, sets a property persistently or touches anything but the module's .so + module.prop.

## 11. What to send back
`base.log`, the gpu = 2 logs (grep `hwcshim`), the `gpu live` / `perf live` lines, dmesg before/after, the A/B table, the owner's answers to 5 a-f and 7 (1)-(3), the composer pid before/after of every step.
