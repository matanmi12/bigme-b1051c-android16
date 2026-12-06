# Device log 2026-11-28: con_b6 test shim (B6 luminance-adaptive contrast)

Approved by the owner: in-place shim swap, composer + SurfaceFlinger restart, setprop. No reboot, no partition write, no module.prop change.

- Live before: module b1051c-eink-compat 0.1.57, .so md5 0a38ebc3b88b75e9fdb214124f209350 = work/shim/out/textenh-20261128 (stripped).
  Reproduced byte-identical from backups/hwcshim-pre-lutfile-20261128.cpp. The current work/shim/hwcshim.cpp is the later
  "LUT from files" source (builds to ac055144...); the tablet has no /data/vendor/b1051c/color/ LUT files, so it was NOT used for the device build.
- Test build = pre-lutfile source + conb6 patch (research/phase-d/color/pipeline-v2/conb6-shim-20261128.patch, same edit also applied to work/shim/hwcshim.cpp;
  backup backups/hwcshim-pre-conb6-20261128.cpp). Output work/shim/out/conb6-20261128/, stripped md5 0eb63f241c8631c97e95c1c96e1414c2.
- 22:45 backup: cp module .so -> /data/local/tmp/hwc-pre-conb6.so.bak (md5 0a38ebc3... verified). New .so pushed to /data/local/tmp/hwc-conb6.so.
- 22:45 setprop ctl.stop vendor.hwcomposer-2-3; cat new > module .so (same inode/label vendor_file); ctl.start composer; ctl.restart surfaceflinger.
  Verified: module file and /vendor/lib64/hw/... md5 0eb63f24..., composer pid 6855 + SF running, no new tombstone.
- Tablet fell asleep by timeout during the swap (22:45:45); woken with KEYCODE_WAKEUP, HOME, one swipe.
- setprop vendor.debug.hwc.shim.con_b6 1 -> log: "colour tables: vivid=50 contrast=50 brightness=50 mode=4 ... gamut=1 lut_interp=1 conb6=1 path=3D-LUT (165 ms)".
  Left at 1.
- Rollback: adb shell "su -c 'setprop vendor.debug.hwc.shim.con_b6 0'" (A/B, instant, cached tables).
  Full restore: setprop ctl.stop vendor.hwcomposer-2-3; cat /data/local/tmp/hwc-pre-conb6.so.bak > /data/adb/modules/b1051c-eink-compat/system/vendor/lib64/hw/hwcomposer.mtk_common.so;
  setprop ctl.start vendor.hwcomposer-2-3; setprop ctl.restart surfaceflinger. (md5 must be 0a38ebc3...)

## 22:56 module files updated to eink-compat 0.1.58 (con_b6 1 as a boot default)
- Backups: /data/local/tmp/post-fs-data.sh.0157.bak, module.prop.0157.bak (hwc-pre-conb6.so.bak left in place).
- post-fs-data.sh (md5 2742e404...) and module.prop (fe19ee7c...) written with `cat >` into /data/adb/modules/b1051c-eink-compat/ (labels/modes unchanged). .so already 0eb63f24... (module + /vendor).
- Verified: getprop vendor.debug.hwc.shim.con_b6 = 1, module.prop version=0.1.58 versionCode=59. No reboot, no restart of composer/SF. Details: research/phase-d/color/pipeline-v2/MODULE-0.1.58.md
