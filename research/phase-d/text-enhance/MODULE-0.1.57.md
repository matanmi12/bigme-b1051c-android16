# eink-compat 0.1.57 module package (text enhancement) - 2026-11-28

Status: built locally only. Nothing installed by this step, nothing on the device changed, nothing published.

## What changed vs 0.1.56
- post-fs-data.sh: after the colour pipeline v2 lines, `# Text enhancement (...)` + `sp vendor.debug.hwc.shim.text 50`. Nothing else.
- system/vendor/lib64/hw/hwcomposer.mtk_common.so = work/shim/out/textenh-20261128/hwcomposer.mtk_common.stripped.so
  (md5 0a38ebc3b88b75e9fdb214124f209350; source work/shim/hwcshim.cpp sha256 718b69dedacb31b2f0610d06ed40293e4ee54727ac1535d6f93cec1decca7564, verified).
- module.prop: 0.1.57 / versionCode 58, description gets a 0.1.57 sentence. updateJson untouched.
- Zip: work/module/b1051c-eink-compat-v0.1.57.zip, sha256 3dd07d18872b0a4603c8b05ab998e2c5c55611196058b29b028959f42040869e,
  md5 9f2a2da092f7da3599d8f373a9da971e, 915409 bytes. Same 17 entries, same order as 0.1.56; only post-fs-data.sh, module.prop and the .so differ. unzip -t clean.
- Prepared in the private tree only (NOT published): work/rom/updates/b1051c-eink-compat.json (0.1.57 / 58, zipUrl on pre-release beta1-20261112) and a 0.1.57 section in .md. Publishing needs a separate owner OK, plus uploading the zip as a release asset.

## Backup / rollback
- Backup: backups/eink-compat-0.1.56-pre-textenh/ (post-fs-data.sh, module.prop, hwcomposer.mtk_common.so md5 868b008d478b9325ede5cbde445c43a9 = 0.1.56 shim).
- Rollback: work/module/b1051c-eink-compat-v0.1.56.zip or the backup files. Quick runtime off: `setprop vendor.debug.hwc.shim.text 0` (or "").

## Device steps to apply LIVE without reboot - NOT EXECUTED, needs the owner's approval
1. Verify the .so is already the new one (no copy): `md5sum /data/adb/modules/b1051c-eink-compat/system/vendor/lib64/hw/hwcomposer.mtk_common.so /vendor/lib64/hw/hwcomposer.mtk_common.so` -> both 0a38ebc3...
2. Backup live files: `cp -p` post-fs-data.sh and module.prop to /data/local/tmp/*.pre-0.1.57.
3. adb push the new post-fs-data.sh and module.prop to /data/local/tmp, then as root write IN PLACE so owner/mode/label stay:
   `cat /data/local/tmp/post-fs-data.sh > /data/adb/modules/b1051c-eink-compat/post-fs-data.sh` (same for module.prop); never mv/cp over them.
4. Verify: `ls -lZ` (post-fs-data.sh 0755, module.prop 0644, same label as before), md5 equal to the zip's copies.
5. The text prop is already 70 at runtime from the eye test: set `setprop vendor.debug.hwc.shim.text 50` (owner-approved value) so runtime matches the boot default. No composer/SF restart needed.
6. Log the device change in research/phase-c/settings-changes.log at that time.

## Later (not done)
work/rom/payload.json lines 65-66 reference the 0.1.56 zip -> change to 0.1.57 when the ROM payload is next built.

## UPDATE 2026-11-28 (owner decision): text enhancement OFF by default
- post-fs-data.sh now `sp vendor.debug.hwc.shim.text 0` (comment: off by default, adds ~40 ms per full-page refresh in HD 256 / Regal; 50 = owner-tested strength). module.prop description: off by default, set `vendor.debug.hwc.shim.text 50` to enable. Version stays 0.1.57 / 58. The .so is unchanged (md5 0a38ebc3...).
- New zip work/module/b1051c-eink-compat-v0.1.57.zip: md5 1bd1d138452e41872a931309e5475228, sha256 7dbf4c77bf4d92bc9126eb551360f1767ab566fe9e727ab18c573a7602c8367f, 916147 bytes, same 17 entries/order, unzip -t clean.
- The superseded default-50 zip is kept as work/module/b1051c-eink-compat-v0.1.57.zip.text50-superseded (md5 9f2a2da0..., sha256 3dd07d18...). It was uploaded to the beta1 release for a few minutes before the json went public, then replaced with --clobber; hashes above in the table of this file's first section are the superseded ones.
- The device tablet currently runs text 50 at runtime (owner eye test); the in-place install steps above would now set 0 at boot.
