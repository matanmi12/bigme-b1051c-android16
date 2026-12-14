# Device log 2026-12-08 cadence investigation
Initial props (su getprop): fps_limit=0 disable_eink_vsync=1 disable_eink_vsync_for_fast=1 global_refresh_mode=180 shim.scroll=178 shim.perf=0 scroll_clean=1 nav_mode=178 is_scrolling=0; stay_on_while_plugged_in=0
Pushed: /data/local/tmp/cad_play, cad_drag.txt (to be removed)
## base:  (raw) 23:58:48
## swipe:  (swipe) 00:00:06
## scroll0: setprop vendor.debug.hwc.shim.scroll 0 (raw) 00:00:38
## scroll179: setprop vendor.debug.hwc.shim.scroll 179 (raw) 00:01:01
## vsyncfast0: setprop vendor.xrz.disable_eink_vsync_for_fast 0 (raw) 00:01:32
## vsync0: setprop vendor.xrz.disable_eink_vsync 0 (raw) 00:01:55
## fps30: setprop vendor.xrz.fps_limit 30 (raw) 00:02:18
gm prop: global_refresh_mode=180 initially
## gm179: setprop vendor.xrz.global_refresh_mode 179 (raw) 00:04:55
## gm178: setprop vendor.xrz.global_refresh_mode 178 (raw) 00:05:20
## gm179sw: setprop vendor.xrz.global_refresh_mode 179 (swipe) 00:05:44
Runs (each: perf=2, 12 s raw-evdev drag in Settings unless noted; restored after each):
base; swipe (input swipe); scroll0 (shim.scroll 0 -> restored 178); scroll179 (-> 178); vsyncfast0 (disable_eink_vsync_for_fast 0 -> 1); vsync0 (disable_eink_vsync 0 -> 1); fps30 (fps_limit 30 -> 0; HWC rewrites it every commit); gm179/gm178/gm179sw (vendor.xrz.global_refresh_mode 179/178 -> 180).
Read-only: /proc/<composer>/task/1538/syscall + mem sampling (found nanosleep 120 ms), dmesg.
Final: perf 0, scroll 178, global_refresh_mode 180, disable_eink_vsync 1, _for_fast 1, fps_limit 0 (read back OK). cad_* files removed. Home screen. Raw logs: research/phase-d/scroll-cadence-20261208/
