# Device log 2026-12-08 lab8 (module 0.1.61-lab8 test), serial <SERIAL>; run dir research/phase-d/lab8-20261208/runs/20261208-075656
- Step 1 read-only baseline: getprop, module.prop (0.1.62 / 63), sha256 of live shim 4c853a13 (vendor + module), battery 98 % USB, stay_on_while_plugged_in=0, composer 1384, SF 2002, tombstones: 4 old files from 06.12 (baseline.txt, baseline2.txt)
- Step 2 Mac: lab8 zip sha256 19a136cb... OK
- adb push zip to /data/local/tmp/lab8.zip, su -c magisk --install-module (install-lab8.txt, clean), rm zip, adb reboot (the one reboot)
- boot_completed, keyevent 82 + swipe, shim sha256 b4ad4a06, module.prop 0.1.61-lab8, composer 1386 / SF 1998, hwcshim startup lines OK, no new tombstones, crash buffer empty, Settings screencap looked at (UI alive)
- pushed gs_play (play.c ARM build), gs_a.txt (= gs_drag30, 30 s dense drag x=900..1900 raw), gs_b.txt (= gs_short), gs_t.txt (= type15, taps in Settings search), lab_win.sh to /data/local/tmp
- svc power stayon true; setprop vendor.debug.hwc.shim.{scroll_wait_ms 0, ct_snap 1, perf 2, ct_fp 1, gpu 0}; opt toggled per round
- 6 rounds, alternating opt 1,0,1,0,1,0 (r1..r6; 3 per arm instead of the 2 asked): each = 30 s drag + 22 s short drags + 5 shade cycles (cmd statusbar) + 5 Settings open/HOME + search-field typing (APP_SEARCH_SETTINGS, ~40 taps of random letters, screenshot checked) + host logcat -b all; logs r*_opt*.log
- end: setprop opt 1, perf 0, ct_fp 0, gpu 0 (ct_snap 1, scroll_wait_ms 0 stay); removed gs_* + lab_win.sh from /data/local/tmp (listing identical to before); svc power stayon false; HOME; no host logcat left
- sanity: logcat -b crash empty, no new tombstones, composer/SF pids unchanged since boot, 0 ret=-1, 0 W/E hwcshim lines in windows

## Scroll mode 178 -> 179 (eye test, runtime)
- Prop vendor.debug.hwc.shim.scroll (read per commit in refresh_knobs; 179 only acts while a drag is scrolling and the app mode is 178). Set 178 -> 179 via su setprop, read back 179.
- perf 1 for ~22 s then 0: no scroll commits in the window (owner not scrolling; only mode=b1 commits) -> 0xb3 NOT confirmed from logs.
- Overwrite risk: E-Ink Control per-app profiles (Profiles.java) setprop scroll on foreground-app/profile change; module scripts only set it? not at boot (post-fs-data sets scroll_clean/scroll_wait_ms only).
- Back: adb -s <SERIAL> shell 'su -c "setprop vendor.debug.hwc.shim.scroll 178"'

## Scroll mode capture (perf=1, 90 s window, logcat -v epoch)
- Log: /private/tmp/claude-501/s/497387657035/scratchpad/lab8-logcat.txt; samples: .../lab8-samples.txt
- vendor.debug.hwc.shim.scroll = 179 at start and in all 45 samples (never changed). vendor.xrz.is_scrolling read empty from adb shell (not readable, avc denial) - state unknown.
- perf was set back to 0 (read back 0); no logcat process left.
- Per-commit modes from the kernel "update image" lines (177 commits in ~63 s of log): 0xb4 = 102, 0xb2 = 63, 0xb1 = 5, 0x4 = 7, 0xb3 = 0. (The shim itself logged only 2 mtk_commit lines + 2 perf n=60 lines at perf=1.)
- Scroll bursts used 0xb2 (178), not 0xb3: burst 1 ~22.1-33.0 s (59 commits, ~5/s, peaks ~10/s), burst 2 ~45.6-46.8 s (12 commits, ~9/s). First 0xb1 commit preceded the first 0xb2 by ~0.17 s (burst 1) and ~0.85 s (burst 2, 4x 0xb1 first).

## Scroll 179 diagnosis (09:15-09:25, no reboot, runtime knobs only)
- Run dir: research/phase-d/lab8-20261208/runs/20261208-091543-scroll179 (raw logcat -b all epoch + su dmesg + is_scrolling samples ~20 ms per run; tables.txt; run scripts; gesture files).
- Pushed gs_play, gs_a.txt (rotating: drag15 / short / flick / slow), lab_win.sh; removed at end (/data/local/tmp listing identical to tmp-before.txt). stayon usb during run, false at end; HOME.
- Runs (Settings in front, global_refresh_mode 180): scroll=178 perf2 drag15 -> 505 shim commits all 0xb2, kernel 0xb2; scroll=179 perf2 drag15 -> 412 shim commits all 0xb3 (is_scrolling 1 each), kernel 0xb3; also short, flick, slow-drag gestures and perf 1 : all 0xb3, zero 0xb2 while is_scrolling=1.
- Conclusion: 179 works at runtime with raw-evdev drags; the owner-finger capture (0xb2, ORIGINAL 0xb2 -> REWRITTEN 0xb2 at 718.954) is not reproduced; cause there not proven (g_scrolling was 0 or vendor 178 came without einkd's is_scrolling).
- End: perf 0, ct_fp 0, scroll left 179 (shown to give 0xb3), gc16_req counter moved by the shim itself (4316473 -> 5005146).

## 09:22-09:24 finger capture (runs/20261208-092159-finger)
perf=2 for 120 s then back to 0 (read back 0). Logcat, getevent event5 (read-only), is_scrolling/scroll sampler (1582 samples, ~70 ms period). Result: NO finger scrolling in the window: getevent empty, is_scrolling = 0 in all samples, only 2 shim commits (mode 0xb4, 60 s apart, launcher clock tick). No conclusion on real-finger path possible. Device files removed, stray getevent process killed. Foreground: Lawnchair launcher. einkd running (pid 3277).

## 08.12 09:25-09:31 finger2 capture (read-only, owner scrolled by hand)
runs/20261208-092509-finger2/: 360 s getevent (event5, no grab) + is_scrolling sampler (30 ms) + logcat + 3 dmesg dumps; perf was 2 during, set back to 0. 41 finger touches (Settings, later Chrome). Result: the real finger got the fast path: is_scrolling 1 at +37..54 ms after down (= first frame past 10 px), commits 0xb3 at 18-31/s (long drags 28-31/s), color ~9 ms, ioctl ~11 ms. The earlier 5/s 0xb2 observation did not reproduce with scroll=179 / scroll_wait_ms=0. No device state left changed (perf 0; temp files removed).

## 09:4x - scroll prop reset to 178, profile + capture review (read-only)
- Only change: `setprop vendor.debug.hwc.shim.scroll 178` (read back 178; was 179 from the earlier test).
- einkctl prefs (read-only): no profile for com.android.chrome or com.android.settings (both = Global: refresh 180 Regal, scroll 178 Fast). Stored profiles: kindle, keep, koreader, @shade, @recents. Profiles.apply writes the scroll prop only when forced or when the resolved value differs from the app's in-memory last value, so a manual 179 survives app switches unless a forced apply (tile / settings change) or an app with its own scroll value comes up.
- Capture finger2: all 41 gestures (uptime 5267-5318) were in Settings; Chrome came to front at 09:26:50, after the last touch. No Chrome scrolling in the capture. Settings post-lift: is_scrolling stays 1 for 0.54-1.0 s after lift (2.0 s once); the post-reset commits go out as 0xb4 (Regal, colour 98-135 ms) and 0x4 (full), 2-5 commits within 1.5 s.

## 08.12 ~09:55-10:05 GPU live test, lab8 shim (b4ad4a06), no reboot, runtime knobs only
- Run dir: research/phase-d/lab8-20261208/runs/20261208-095606-gpulive/ (base0 / shadow1 / live1: logcat -b all, dmesg, pre/post composer RSS, stats.txt, scripts).
- Phase 1 (gpu 1, gpu_var 0, gpu_cmp 10, 15 s injected drag + 3 shade + 3 app open/home): no errors; 37 compares: 28 exact, 3 deferred (HD256 smoothing), 6 differ, every one coincides with the client target changing during the GPU/CPU window (content race, known effect). Shadow lowers commits/s to 20 (vs 33.5 gpu 0).
- Phase 2 (gpu 2, gpu_verify 8, gpu_var 1): 3 output buffers OK (fds 177 -> 186, /dmabuf:Gralloc, size 18452480, stride 2480), self-test tries 1..23 all inconclusive (client target re-rendered during fast drag), 09:59:25.800 "gpu live: DISABLED for the life of this process: self-test never validated (code 0x18)". Live is dead until the composer restarts; no GPU frame ever reached the kernel. CPU path continued normally (497 commits in 15.3 s, 32.5/s, composer 2.07 cores). Watchdog set gpu 0.
- End: gpu 0, perf 0, ct_fp 0, gpu_var/verify/cmp cleared, stayon false (as found), gs files removed, composer 1386 / SF 1998 unchanged, no new tombstones, crash buffer empty.

## 08.12 10:03-10:10 GPU live test #2 (gpulive2), lab8 shim b4ad4a06, ONE adb reboot
- Run dir: research/phase-d/lab8-20261208/runs/20261208-100340-gpulive2/ (PROCEDURE.txt, pre.txt, boot.log/boot.dmesg.txt, base0.*, arm.log/arm.dmesg.txt, gs_vslow.txt).
- Self-test read from source: try = every commit with mode 0xb2/0xb3 (HOME/app/shade 0xb4/0xb1 never count unless gpu_modes 1), conclusive only if client-target ring newest-seq <= 1, limit 20+gpu_selftest tries then permanent DEAD. Armed with a very slow drag (40 px / 450 ms) on a static Settings screen.
- Reboot ok (composer 1379 / SF 1999). Boot window: only 4 shim commits in the first 110 s, no tables / LUT file loads / errors logged.
- CPU baseline base0 (gpu 0): 495 drag commits in 15.3 s = 32.4/s, comp 2.06 cores, SF 0.82.
- gpu 2 armed 10:08:05: try 1 inconclusive, try 2 validated (var 0 GPU vs CPU nearest: 0 differing px), then the one-time variant check var=1 (hardware trilinear): mean 13.42 / 13.11 levels vs CPU nearest / tetra (> 12) -> "GROSS difference" -> live DISABLED for the life of the composer process (code 0x0). Never ARMED, no GPU frame reached the kernel. Watchdog set gpu 0; CPU commits continued (28 afterwards), no ret=-1, no tombstones, composer/SF unchanged.
- End: gpu 0, perf 0, ct_fp 0, gpu_var/verify/cmp cleared, stayon false (as found 0), HOME, device files removed.

## 08.12 10:13-10:25 GPU live test #3 (gpulive3), lab8 shim b4ad4a06, ONE adb reboot (10:13:19)
- Run dir: research/phase-d/lab8-20261208/runs/20261208-101305-gpulive3/ (base0, arm, slow, live1, drag2, off logs; gl_*.sh, gl_an.py).
- After reboot set scroll_wait_ms 0, ct_snap 1, opt 1, scroll 178, perf 2, stayon usb. Arm: gpu_var 0, gpu_verify 8, gpu_cmp 30, gpu 2, 3 s, very slow drag -> 10:16:37 ARMED after 3 validated self-tests (4 tries), no variant check with var 0, verify #1-8 all exact, 8 GPU frames to kernel ret=0.
- live1 (15 s drag): 23.9 commits/s vs CPU 32.5/s, composer 1.08 vs 2.05 cores, SF 0.92 vs 0.87, GPU util mean 48 % (max 66) vs 0. drag2: 23.3/s. No errors, ret=-1, watchdog, crash. flick cell not run (coordinator: owner leaving; end state changed to gpu 0). First drag2 attempt was a script bug (zsh no word splitting), rerun fine.
- End: gpu 0 ("gpu live: left" logged, CPU commits flow), perf 0, ct_fp 0, stayon false (as found), HOME, gs files removed, gpu_var/verify/cmp cleared.
