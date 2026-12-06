# eink-compat 0.1.58 module package (B6 Color default) - 2026-11-28

Status: built locally and installed live on the tablet (module files + shim; no reboot, no partition write). NOT published, nothing pushed.

## Why
Owner eye test 2026-11-28 of `vendor.debug.hwc.shim.con_b6 1` (B6 Color: luminance-adaptive contrast in the 3D colour table): "looks excellent, integrate it".
Patch: research/phase-d/color/pipeline-v2/conb6-shim-20261128.patch (default 0 is byte-identical to before). Device log: research/phase-c/DEVICE-LOG-20261128-conb6.md.

## What changed vs 0.1.57
- post-fs-data.sh: comment + `sp vendor.debug.hwc.shim.con_b6 1` after the lut_interp line. Nothing else.
- system/vendor/lib64/hw/hwcomposer.mtk_common.so = work/shim/out/conb6-20261128/hwcomposer.mtk_common.stripped.so, md5 0eb63f241c8631c97e95c1c96e1414c2.
- Shim source for 0.1.58: backups/hwcshim-0.1.58-conb6.cpp, sha256 f8146a2c2bc212187629cbbdf1ad704ae499b164c3aebcd5151714ac9665fd58
  = backups/hwcshim-pre-lutfile-20261128.cpp (builds the released 0.1.57 shim, md5 0a38ebc3...; the 0.1.57 zip contains exactly that) + the conb6 patch.
  The patch does not apply cleanly to pre-lutfile (its last hunk, the "colour tables" LOGI line, was made against the LUT-from-files source); that line was edited by hand (+ "conb6=%d", p.conb6).
  Rebuilt with the NDK 26.3 command line of work/shim/build.sh (without the check_no_lut step, which is for the lutfile source): stripped md5 0eb63f24..., byte-identical to the device test build.
- module.prop: 0.1.58 / versionCode 59, description gets a 0.1.58 sentence. updateJson untouched.
- Zip: work/module/b1051c-eink-compat-v0.1.58.zip, 916425 bytes, md5 9ffcc79c2634ce60aebc8262868fb7fb, sha256 691373e6aaa500fd87331c3ee412be28835bed4601a569a7bfbd4d69544a331a.
  Same 17 entries in the same order as 0.1.57; only post-fs-data.sh, module.prop and the .so differ (unzip -t clean). Built from the 0.1.57 zip's contents + those three files.
- TRAP avoided: the module source dir work/module/b1051c-eink-compat/post-fs-data.sh now also carries the parallel "LUT from files" install block (lut_install, ~40 lines).
  That block is NOT in the 0.1.58 zip or on the tablet (the zip was built from the 0.1.57 zip's post-fs-data.sh + the con_b6 lines). The source dir has the conb6 .so, con_b6 line and 0.1.58 module.prop.
- Prepared, NOT published (private tree only): work/rom/updates/b1051c-eink-compat.json (0.1.58 / 59, zipUrl on pre-release beta1-20261112) and a 0.1.58 section in the .md (originals: *.0157.bak next to them).
  Publishing needs the owner's OK plus the zip as a release asset.

## Not done
work/rom/payload.json (lines 65-66) still references the 0.1.57 zip; it changes when the ROM payload is next built.

## Rollback
- Runtime A/B: `setprop vendor.debug.hwc.shim.con_b6 0` (instant, cached tables). Persistent: remove the con_b6 line (or set 0).
- Full: backups/eink-compat-0.1.57-pre-conb6/ (post-fs-data.sh from the source dir with the LUT block, module.prop, 0.1.57 .so 0a38ebc3...), or work/module/b1051c-eink-compat-v0.1.57.zip.
- Device backups: /data/local/tmp/post-fs-data.sh.0157.bak (da3aefed...), module.prop.0157.bak (54d9dcfb...), hwc-pre-conb6.so.bak (0a38ebc3...).

## Device install (done 2026-11-28 22:56, owner-approved task)
Files written in place with `cat >` (label system_file, root:root 0644 as before); md5 on device equal to the zip's: post-fs-data.sh 2742e404dfcf2bbab09f93dc49ff4887, module.prop fe19ee7c76270665636e4a863503e946.
Module .so and /vendor/lib64/hw/hwcomposer.mtk_common.so both 0eb63f24...; getprop con_b6 = 1; module.prop version=0.1.58 versionCode=59 (the Magisk app shows it after a restart of the app; takes effect at boot as it already does at runtime).

## Published (2026-11-28, owner OK)
- Public commit abc8336c6974308c30acac422392efc5edf0eeba on main (files: module.prop, post-fs-data.sh, shim/hwcshim.cpp, rom/updates json + md). Narrow publish by hand; no stage_public.py, lutfile code not included.
- Asset (added to pre-release beta1-20261112, 0.1.57 asset kept): https://github.com/matanmi12/bigme-b1051c-android16/releases/download/beta1-20261112/b1051c-eink-compat-v0.1.58.zip (HTTP 200, md5 9ffcc79c...).
- This doc itself was not copied to the public repo (it mentions the unreleased LUT-from-files feature).
