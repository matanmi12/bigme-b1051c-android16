# Device log 2026-12-07: GPU shadow test (module 0.1.61-gpushadow), serial <SERIAL>
- 22:24 Step 0 baseline (read-only): module 0.1.61 (versionCode 62), shim sha 8d58ce25..., composer pid 1384, SF pid 2011, battery 90 % USB, stay_on_while_plugged_in=0, props saved research/phase-d/gpu-shadow-20261207/runs/20261207-222417/baseline.txt (pixel_interp 2).
- 22:24 svc power stayon usb (restore: svc power stayon false).
- 22:24 Step 1: pushed gpushadow zip, magisk --install-module run (see output in run dir). Announcing: adb reboot now.
- 22:25 Reboot OK. module 0.1.61-gpushadow, shim sha 3f522a23c682... (vendor + module dir). composer pid 1395, SF pid 2009, GL lib mapping count 0 (VmRSS before: 97552 kB at old pid 1384).
- 22:26 setprop vendor.debug.hwc.shim.perf 2 (runtime; previous 0). Pushed /data/local/tmp/gs_play + gs_s.txt gesture scripts (raw evdev to event5). Settings opened via am start; keyguard (lock picture) dismissed by keyevent 82 + swipe (no credential).
- 22:27 Control 1 done (86 commits/15 s, no gpu lines, GL maps count 0). NOW: Step 2 variant 0: setprop vendor.debug.hwc.shim.perf 2; gpu_var 0; gpu 1 (runtime only), gestures via gs_play, am start Settings/HOME, cmd statusbar expand/collapse; at end gpu 0.
- 22:28 Variant 0 run done: gpu=1 var=0 for ~55 s at runtime. init ok (208 ms) but every frame skipped: state skip-noct (handle of ring entry does not match fd); no wrap tried. gpu set back to 0 22:28 (shim logged knob off). pids unchanged 1395/2009. Variants 1,2 and cmp=0 run SKIPPED (identical skip would result; shim cannot be changed). Now final control drag.
- 22:28 final control done; setprop perf 0 (previous 0), gpu 0.
- 22:28 Step 5: removed gs_* test files, pushed production 0.1.61 zip, magisk --install-module run (Done). Announcing: adb reboot now.
- 22:30 Step 5 done: reboot OK, module 0.1.61 (updateJson present), shim sha 8d58ce2534d4..., props = baseline except standby counter (3->1), no shim.gpu/perf prop set, svc power stayon false (stay_on 0), zips removed from /data/local/tmp, screenshot looked at: normal lock picture.

## Round 2 (run dir research/phase-d/gpu-shadow-20261207/runs/20261207-223309)
- 22:33 Step 0 baseline: module 0.1.61, shim sha 8d58ce25..., composer pid 1382, SF 1993, stay_on 0, props in research/phase-d/gpu-shadow-20261207/runs/20261207-223309/baseline.txt
- 22:33 svc power stayon usb (restore: stayon false)
- 22:33 pushed gpushadow2 zip, magisk --install-module (output install.txt); adb reboot now
- 22:35 reboot OK: version 0.1.61-gpushadow2, shim sha 59114413... (vendor+module), composer 1383, SF 2003, unlocked (keyevent 82 + swipe), screenshot normal Settings
- 22:35 pushed /data/local/tmp/gs_play + gs_* scripts; setprop perf 2, gpu 0 (runtime)
- 22:35 control1 done. Variant 0: gs_mix.sh var0 0 (setprop gpu_var 0, gpu 1 runtime)
- 22:39 var0 gpu_var 0 gpu 1 ran ~2.5 min incl gestures: init ok (212 ms), handle<->fd check ok (via=1), then AHardwareBuffer_createFromHandle rc=-22 EINVAL -> DISABLED for life of process, 0 GPU frames. pids unchanged 1383/2003. gpu set 0 by script. Variants 1,2,cmp=0 SKIPPED per rules. Next step 5: final control drag, then restore.
- 22:39 Step 5: perf set 0 (was unset/0), removed gs_* + gs2.zip, pushed production 0.1.61 zip, magisk --install-module (restore-install.txt). adb reboot now.
- 22:40 Step 5 done: reboot OK, 0.1.61 + updateJson, shim 8d58ce25, props = baseline except gc16_req counter, no gpu*/perf props, stayon false (stay_on 0 read back), /data/local/tmp clean. Screenshot checked.

## Round 3 (run dir research/phase-d/gpu-shadow-20261207/runs/20261207-224703)
- 22:47 Step 0 baseline: module 0.1.61, shim sha 8d58ce25..., composer 1386, SF 2014, stay_on 0, props in baseline.txt
- 22:47 svc power stayon usb (restore: stayon false)
- 22:47 pushed gpushadow3 zip, magisk --install-module (install.txt); adb reboot now
- 22:48 reboot OK: version 0.1.61-gpushadow3, shim sha 85b6467c... (vendor+module), composer 1391, SF 2006, unlocked, screenshot normal Settings
- 22:48 pushed gs_play + gesture scripts to /data/local/tmp; setprop perf 2, gpu 0 (runtime)
- 22:49 control 1 done (gs_drag15)
- 22:49 continuous logcat started to var0.full.log; setprop perf 2, gpu_var 0, gpu 1 (runtime)
- 22:49 gpu=1 var=0: init ok, strategy B won on first frame (A all rc=-22); pids unchanged 1391/2006. 22:50 var0 mixed gestures done (gs_r3.sh), pids unchanged
- 22:50 var 1 (gpu_var 1, cmp 30) mixed gestures starting
- 22:53 var1 done: pids unchanged 1391/2006 (script fix: logcat bg redirect; one hang killed host-side only)
- 22:53 var 2 (gpu_var 2, cmp 30) mixed gestures starting
- 22:54 var2 done, pids unchanged. cmp=0 phases: var1c0 then var0c0 (drag only, ~15 s each)
- 22:55 cmp0 phases done; gpu=0, final control drag, perf set 0 (previous unset)
- 22:55 Step 5: removing gs_* from /data/local/tmp, pushing production zip, magisk --install-module; adb reboot now
- 22:57 Step 5 done: reboot OK; see final-state.txt; stayon false; gs_* removed; screenshot final-shot.png
- 22:58 Round 3 complete; RESULTS.txt written in run dir
