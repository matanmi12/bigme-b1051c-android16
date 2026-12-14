# Runbook: eink-compat 0.1.60 on the tablet (stock color tables from files) - for the morning of 2026-12-06

Nothing here has been run. Steps marked **[WRITES]** change the tablet; all others are read-only. Expect ONE reboot (step 7).
No partition is written. Package and design: research/phase-d/color/pipeline-v2/MODULE-0.1.60.md, research/phase-d/color/LUT-AT-INSTALL.md.

Quoting trap: always `adb shell "su -c 'a; b'"` (a plain `adb shell su -c "a; b"` runs only `a` as root).
Paths used (Mac): `B=~/Desktop/Bigme`; the zip `$B/work/module/b1051c-eink-compat-v0.1.60.zip`
(sha256 f5301fc9aa10161699d48cfc46d6ad5d83f66ce7fcd023311a6d627eae2170dd); LUT files `$B/backups/b1051c-luts-20261206/`.
Module dir on the tablet: `/data/adb/modules/b1051c-eink-compat` (called MOD below).

Method (the project's established live update, as for 0.1.58 / 0.1.59): write the module files in place with `cat >` (same inode,
same SELinux label, root:root 0644; the composer is stopped for the .so), not a zip install through Magisk. The zip's
customize.sh guards (device, firmware, vendor HWC sha) only matter on a fresh install; this tablet already passed them with 0.1.59.
Because `lut_install` runs in `post-fs-data`, one reboot is needed for the files to be installed for the composer.
Alternative if ever wanted: `adb push` the zip and `adb shell "su -c 'magisk --install-module /data/local/tmp/b1051c-eink-compat-v0.1.60.zip'"` (applies at the next boot, also one reboot); not rehearsed with this zip.

## 0. Mac, no device
```
B=~/Desktop/Bigme
shasum -a 256 $B/work/module/b1051c-eink-compat-v0.1.60.zip           # f5301fc9...2170dd
shasum -a 256 $B/backups/b1051c-luts-20261206/g_c00*.rgb              # b618749f..., e71c4c8f...
rm -rf /tmp/b1051c-0160 && mkdir /tmp/b1051c-0160 && unzip -q $B/work/module/b1051c-eink-compat-v0.1.60.zip -d /tmp/b1051c-0160
md5 /tmp/b1051c-0160/post-fs-data.sh /tmp/b1051c-0160/module.prop /tmp/b1051c-0160/system/vendor/lib64/hw/hwcomposer.mtk_common.so
#   e809631126c295a1fdaf5ede04ea2901 / 9e25e90f353bbd9defca315cc9e8892e / 52981fb95a299b73bb127839720e91a9
```

## 1. Pre-checks on the tablet (read-only)
```
adb devices                                                            # "device"
adb shell "su -c 'id; getprop ro.vendor.build.version.incremental'"    # uid=0, mp1V15125
adb shell "su -c 'M=/data/adb/modules/b1051c-eink-compat; grep -E \"^version\" \$M/module.prop; md5sum \$M/post-fs-data.sh \$M/system/vendor/lib64/hw/hwcomposer.mtk_common.so /vendor/lib64/hw/hwcomposer.mtk_common.so'"
#   version=0.1.59 / versionCode=60; 2742e404dfcf2bbab09f93dc49ff4887; 05c7a0b143791b8afaf4dee3d73101a2 (module file and /vendor file)
adb shell "su -c 'ls -ldZ /data/vendor/b1051c /data/vendor/b1051c/color /data/adb/b1051c/lut /data/local/tmp/b1051c-lut; ls /system/bin/sha256sum; df /data | tail -1'"
#   /data/vendor/b1051c exists; the other three do NOT exist yet; sha256sum present; plenty of space
adb shell "su -c 'logcat -d | grep -E \"colour tables|b1051c-compat\" | tail -5'" > $B/research/phase-c/lut-pre-0159.log   # baseline line (with the LUT compiled in)
```
Stop here if anything differs (especially the md5s: another change may have been installed).

## 2. [WRITES] Device backups of what will be overwritten
```
adb shell "su -c 'M=/data/adb/modules/b1051c-eink-compat; cat \$M/post-fs-data.sh > /data/local/tmp/post-fs-data.sh.0159.bak; cat \$M/module.prop > /data/local/tmp/module.prop.0159.bak; cat \$M/system/vendor/lib64/hw/hwcomposer.mtk_common.so > /data/local/tmp/hwc-0159.so.0159.bak; md5sum /data/local/tmp/*.0159.bak'"
#   must show 2742e404dfcf2bbab09f93dc49ff4887 (post-fs-data), 63ca9873503527358522aaaf2547ebaf (module.prop of 0.1.59) and 05c7a0b143791b8afaf4dee3d73101a2 (.so)
```
Also keep on the Mac: `$B/work/module/b1051c-eink-compat-v0.1.59.zip` is the full rollback.

## 3. [WRITES] Put the two LUT files in the drop box
Preferred (installer, verifies the pins on the Mac first, then pushes; shell can write the drop box, no root needed):
```
cd $B/work/rom/release-src && /opt/homebrew/bin/python3.14 -I -B inkognito.py luts \
  --bmp-dir $B/work/shim/lut --out $B/backups/b1051c-luts-20261206 --push
```
Expect two `sha` lines (b618749fb44c40ec, e71c4c8fc34b66a4) and "Done. Restart the tablet ONCE". If `--push` misbehaves, by hand:
```
adb shell "mkdir -p /data/local/tmp/b1051c-lut"
adb push $B/backups/b1051c-luts-20261206/g_c001.rgb $B/backups/b1051c-luts-20261206/g_c002.rgb /data/local/tmp/b1051c-lut/
adb shell "su -c 'sha256sum /data/local/tmp/b1051c-lut/*.rgb; ls -l /data/local/tmp/b1051c-lut'"   # both pins, 786432 B each
```
Harmless until the new post-fs-data runs; the files just wait. (Do not reboot before step 5.)

## 4. [WRITES] Stage the new module files on the tablet and verify them
```
adb push /tmp/b1051c-0160/post-fs-data.sh /tmp/b1051c-0160/module.prop /data/local/tmp/
adb push /tmp/b1051c-0160/system/vendor/lib64/hw/hwcomposer.mtk_common.so /data/local/tmp/hwc-0160.so
adb shell "su -c 'cd /data/local/tmp; md5sum post-fs-data.sh module.prop hwc-0160.so'"
#   e809631126c295a1fdaf5ede04ea2901 / 9e25e90f353bbd9defca315cc9e8892e / 52981fb95a299b73bb127839720e91a9
```
(The two scripts land in /data/local/tmp as shell-owned files named like the module files; they are copied below, not moved.)

## 5. [WRITES] Install in place (no reboot yet)

> **SUPERSEDED 2026-12-06:** do not swap the shim in place (breaks panel GC16 refresh until reboot). Install via `magisk --install-module <zip>` + reboot.

Scripts first, then the shim with the composer stopped (recipe from MODULE-0.1.59.md / bigme-fps-budget):
```
adb shell "su -c 'M=/data/adb/modules/b1051c-eink-compat; cat /data/local/tmp/post-fs-data.sh > \$M/post-fs-data.sh; cat /data/local/tmp/module.prop > \$M/module.prop; md5sum \$M/post-fs-data.sh \$M/module.prop'"
adb shell "su -c 'M=/data/adb/modules/b1051c-eink-compat; setprop ctl.stop vendor.hwcomposer-2-3; cat /data/local/tmp/hwc-0160.so > \$M/system/vendor/lib64/hw/hwcomposer.mtk_common.so; setprop ctl.start vendor.hwcomposer-2-3; sleep 2; setprop ctl.restart surfaceflinger'"
adb shell "su -c 'M=/data/adb/modules/b1051c-eink-compat; md5sum \$M/system/vendor/lib64/hw/hwcomposer.mtk_common.so /vendor/lib64/hw/hwcomposer.mtk_common.so; ls -lZ \$M/system/vendor/lib64/hw/hwcomposer.mtk_common.so'"
#   both 52981fb9...; the label as before (system_file / vendor_file as the 0.1.59 file had; the bind mount shows the same bytes)
```
The screen blanks for a moment while the framework restarts. If the display does not come back within ~30 s: go to Rollback.
Intermediate check (new shim running, files not installed yet, so the fallback look):
```
adb shell "su -c 'sleep 5; logcat -d | grep -E \"lut:|colour tables\" | tail -5'"
#   "lut: /data/vendor/b1051c/color/g_c001.rgb not loaded (No such file or directory ...): stock-LUT stage skipped" and a
#   "colour tables: ... (no stock LUT file)" line. This proves the new binary is the one running. Colors are paler until the reboot.
```

## 6. Quick look at the module state before rebooting (read-only)
```
adb shell "su -c 'ls /data/adb/modules/b1051c-eink-compat; ls /data/adb/modules/b1051c-eink-compat/disable 2>&1; ls -l /data/local/tmp/b1051c-lut'"   # no 'disable' file; the 2 files still in the drop box
```

## 7. [WRITES] ONE reboot
Announce it; do not long-press the power key (Magisk bootloop protection). Use `adb reboot` and wait.
```
adb reboot && adb wait-for-device
until [ "$(adb shell getprop sys.boot_completed | tr -d '\r')" = 1 ]; do sleep 3; done
```
If it does not come up (adb offline for > 3 min): see Rollback, "no boot".

## 8. Post-checks (read-only)
```
adb shell "su -c 'ls -l /data/vendor/b1051c/color/ /data/adb/b1051c/lut/ /data/local/tmp/b1051c-lut/ 2>&1'"
#   color/: g_c001.rgb and g_c002.rgb, 786432 B each, root root, -rw-r--r--; lut/: the same two; drop box: empty or "No such file" (the script rmdir-ed it)
adb shell "su -c 'ls -ldZ /data/vendor/b1051c/color /data/adb/b1051c/lut; ls -Z /data/vendor/b1051c/color/'"
#   color/ and both files: u:object_r:vendor_data_file:s0 ; lut/ drwx------ root
adb shell "su -c 'sha256sum /data/vendor/b1051c/color/g_c00*.rgb'"       # b618749f..., e71c4c8f...
adb shell "su -c 'logcat -d | grep -E \"b1051c-compat|lut:|colour tables\"'"
```
Expected log lines: `b1051c-compat: color LUT g_c001.rgb: installed from the drop box` and the same for g_c002.rgb (once each); NO
"stock-LUT stage skipped" line from post-fs-data; from the shim `lut: /data/vendor/b1051c/color/g_c001.rgb loaded` and `... g_c002.rgb loaded`
(lut_load reads both files together at the first table build that wants a LUT); and a `colour tables: vivid=50 contrast=50 brightness=50 mode=... ok_sat=60(n20) ... lut=-1 cal=0 gamut=1 lut_interp=1 conb6=1 path=3D-LUT (NN ms)`
line that does NOT contain "(no stock LUT file)". If the log buffer already rolled over, force a table build and read the line:
`adb shell "su -c 'V=\$(getprop vendor.debug.hwc.shim.ok_sat); echo old=\$V; setprop vendor.debug.hwc.shim.ok_sat 61; sleep 3; logcat -d | grep \"colour tables\" | tail -1; setprop vendor.debug.hwc.shim.ok_sat \${V:-60}'"`
(if the prop was unset the shim's default is 60: set it back to 60 or `setprop ... ""`; touch the screen so a frame is drawn).
Module identity: `adb shell "su -c 'grep -E \"^version\" /data/adb/modules/b1051c-eink-compat/module.prop; md5sum /vendor/lib64/hw/hwcomposer.mtk_common.so'"` -> 0.1.60 / 61, 52981fb9...
Other health: `adb shell "su -c 'getprop vendor.debug.hwc.shim.con_b6; getprop vendor.debug.hwc.shim.gamut'"` -> 1, 1; `dumpsys SurfaceFlinger | grep hwcshim` present;
`logcat -d | grep -E 'FATAL|b1051c.*(crash|died)'` empty; tombstones unchanged: `ls -l /data/tombstones | tail -3`.

## 9. Same-look check
Host-proven: for the live defaults (gamut 1, lut_interp 1, vivid_fast 1, ok_sat 60, con_b6 1, smooth 1) and 14 other parameter sets the 3D table
built by the 0.1.60 code from these two files is byte-identical to the table built by the 0.1.59 code with the LUTs compiled in.
On the device the objective proxy is: the two pinned files are installed (step 8), the shim logs `loaded` x2, and the colour-tables line shows
`path=3D-LUT` without "(no stock LUT file)" (same code path, same inputs as 0.1.59). There is no shim dump of the table.
Optional, unproven: the composer's last commit buffer fd is printed as `own_fd=` in `dumpsys SurfaceFlinger | grep "colour:"`; with a fixed static
screen (e.g. the sleep frame or a fixed test image) `/proc/$(pidof android.hardware.graphics.composer@2.3-service)/fd/<own_fd>` could be read as root and md5-ed
before / after (pre-change needs the 0.1.59 .so, so this only works as A/B by doing the rollback and the install twice). Not recommended unless the owner wants it; reading a dma-buf by read() may fail.
Owner glance: one look at the baseline color card (as in the 2026-11-28 tests) is the final confirmation.

## 10. Rollback (each line **[WRITES]**)
Fast, files only (the tablet is up; this is the 0.1.59 state; `lut_install` is gone from post-fs-data so the dormant LUT files do nothing):

> **SUPERSEDED 2026-12-06:** do not swap the shim in place (breaks panel GC16 refresh until reboot). Install via `magisk --install-module <zip>` + reboot.

```
adb shell "su -c 'M=/data/adb/modules/b1051c-eink-compat; cat /data/local/tmp/post-fs-data.sh.0159.bak > \$M/post-fs-data.sh; cat /data/local/tmp/module.prop.0159.bak > \$M/module.prop; setprop ctl.stop vendor.hwcomposer-2-3; cat /data/local/tmp/hwc-0159.so.0159.bak > \$M/system/vendor/lib64/hw/hwcomposer.mtk_common.so; setprop ctl.start vendor.hwcomposer-2-3; sleep 2; setprop ctl.restart surfaceflinger; md5sum \$M/post-fs-data.sh \$M/module.prop \$M/system/vendor/lib64/hw/hwcomposer.mtk_common.so'"
#   2742e404dfcf2bbab09f93dc49ff4887 / 63ca9873503527358522aaaf2547ebaf / 05c7a0b143791b8afaf4dee3d73101a2
```
(the .so of 0.1.59 is a full copy of the LUTs, so the look returns at once; the rollback does not need a reboot, but `/vendor/...` and the module file are in sync only after the above.)
Optional cleanup of the LUT files (any time): `adb shell "su -c 'rm -f /data/vendor/b1051c/color/g_c00?.rgb'"` (look falls back with 0.1.60, no crash; the next boot with 0.1.60 restores them from the private store `/data/adb/b1051c/lut`; remove that too to forget them: `rm -rf /data/adb/b1051c/lut`).
No boot (adb offline > 3 min after step 7): wait for Magisk's bootloop protection (several reboots), or boot and run `adb shell "su -c 'touch /data/adb/modules/b1051c-eink-compat/disable'"` as soon as adb answers, then reboot; the module's own files stay but the shim is not used while it is disabled. If adb never comes: the same file-level rollback needs a root shell; otherwise the earlier recovery paths in docs/PHASE-C-RUNBOOK.md apply (no partition write is part of this runbook). Last resort on the Mac: nothing in this step has touched a partition.
Full: reinstall `$B/work/module/b1051c-eink-compat-v0.1.59.zip` (Magisk app or `magisk --install-module`) and reboot.

## 11. The three device-only open points (from LUT-AT-INSTALL.md) and how each is confirmed
1. `sha256sum` and `/data/local/tmp` readable inside `post-fs-data` on this ROM. Confirmed when, after the reboot, the drop box is empty / gone AND the
   private store `/data/adb/b1051c/lut/` holds two files whose `sha256sum` equals the pins AND the log has "installed from the drop box" x2. If the drop box still
   holds the files: the script could not read/verify them (look for "in the drop box is not the stock ... ignored" or "0 of 2 present"); then run the same step 3 again after boot and
   reboot, or check `ls -ldZ /data/local/tmp/b1051c-lut` and `logcat | grep avc`.
2. SELinux label after `restorecon`. `ls -Z /data/vendor/b1051c/color/` = `u:object_r:vendor_data_file:s0` for the dir and both files, and
   `adb shell "su -c 'logcat -d | grep -E \"avc: *denied\" | grep -E \"g_c00|b1051c/color\"'"` is empty (also `dmesg | grep avc | grep color`).
   The composer's ability to read them is shown by the shim's `lut: ... loaded` lines (it opens them as hal_graphics_composer_default).
3. That the look equals today's on the panel. Step 9: no "(no stock LUT file)", `loaded` x2, `path=3D-LUT`; plus the owner's glance at the baseline card. If colors look paler
   than yesterday: the LUT stage is missing, re-read step 8 first.

## Notes
- Re-pushing the files later (e.g. after a data wipe) is `luts --push` + one reboot; module updates and ROM updates keep `/data/adb/b1051c/lut/`.
- Nothing in this runbook publishes anything or touches git; payload.json / rom/updates are not changed by it.
