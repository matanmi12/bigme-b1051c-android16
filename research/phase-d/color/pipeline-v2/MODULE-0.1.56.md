# eink-compat 0.1.56 module package (colour pipeline v2) - 2026-11-28

Status: built locally only. Nothing installed, nothing on the device changed, nothing published.

## What changed vs 0.1.55
- post-fs-data.sh: comment fix (ok_sat sits on top of the active colour profile) + new boot props
  `sp vendor.debug.hwc.shim.gamut 1` and `sp vendor.debug.hwc.shim.lut_interp 1`.
- system/vendor/lib64/hw/hwcomposer.mtk_common.so = work/shim/out/colorv2b-20261128/hwcomposer.mtk_common.stripped.so
  (md5 868b008d478b9325ede5cbde445c43a9; source work/shim/hwcshim.cpp sha256 a52f9650...; = 0.1.55 source + perf knob (0) + gamut/lut_interp knobs).
- module.prop: version 0.1.56, versionCode 57, description gets a 0.1.56 sentence (module has no separate changelog file). updateJson untouched.
- Zip: work/module/b1051c-eink-compat-v0.1.56.zip, sha256 2a7dda3ec836590028b08a8d38cc8a2730bcbdd9d262a400bb00c91c35767df9, md5 29e955b152e81f09513766b2ea5a2d70.
  Same 17 entries in the same order as the 0.1.55 zip; only post-fs-data.sh, module.prop and the .so differ.
- Note: the 0.1.55 zip's post-fs-data.sh predates the scroll_clean 2 line (added 2026-11-28 to the source); 0.1.56 therefore also carries scroll_clean 2.

## Backup / rollback
- Backup: backups/eink-compat-0.1.55-pre-colorv2/ (post-fs-data.sh, module.prop, hwcomposer.mtk_common.so md5 1a2e272c8c88a43e382cfd67a04722cf; the source post-fs-data.sh there already has scroll_clean 2).
- Rollback: work/module/b1051c-eink-compat-v0.1.55.zip (original 0.1.55 without scroll_clean) or the backup files. Device has /data/local/tmp/hwcomposer.mtk_common.so.prod-0.1.55.bak (1a2e272c).

## Device steps to apply LIVE without reboot - NOT EXECUTED, needs the owner's approval
1. Verify the .so on the device is already the new one (no copy): `md5sum /data/adb/modules/b1051c-eink-compat/system/vendor/lib64/hw/hwcomposer.mtk_common.so /vendor/lib64/hw/hwcomposer.mtk_common.so` -> both 868b008d...
2. Backup the live files: `cp -p` post-fs-data.sh and module.prop to /data/local/tmp/*.pre-0.1.56.
3. adb push the new post-fs-data.sh and module.prop to /data/local/tmp, then as root write them IN PLACE so owner/mode/label stay:
   `cat /data/local/tmp/post-fs-data.sh > /data/adb/modules/b1051c-eink-compat/post-fs-data.sh` (same for module.prop); never mv/cp over them (label).
4. Verify: `ls -lZ` (root, post-fs-data.sh 0755, module.prop 0644, same SELinux label as before), sha256/md5 equal to the zip's copies.
5. Props gamut 1 / lut_interp 1 are already set at runtime (survive composer restarts); the new file only makes them persistent across reboot. No composer/SF restart needed.
6. Log the device change in research/phase-c/settings-changes.log at that time.

## Later (not done): ROM payload
work/rom/payload.json lines 65-66 reference modules/10-b1051c-eink-compat-v0.1.55.zip / work/module/b1051c-eink-compat-v0.1.55.zip -> would change to 0.1.56. Public update channel (work/rom/updates/b1051c-eink-compat.json: version, versionCode 57, zipUrl; .md: 0.1.56 section) and any release asset need the owner's publish approval.
