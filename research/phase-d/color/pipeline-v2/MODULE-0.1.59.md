# eink-compat 0.1.59 module package (outlined time of sleep, clock.bin CK2) - 2026-12-05

Status: built locally, installed live on the tablet (module files + shim, no reboot, no partition write). NOT published, nothing pushed. Stage 3 of the Lock & Sleep plan.

## Provenance
- Live shim before: 0.1.58, md5 0eb63f241c8631c97e95c1c96e1414c2 (module dir, /vendor/lib64/hw and the 0.1.58 zip all equal). Rebuilt today from backups/hwcshim-0.1.58-conb6.cpp with the NDK 26.3 command line of work/shim/build.sh plus `-I work/shim` (lut_data.h): byte-identical md5 0eb63f24... (toolchain check).
- work/shim/hwcshim.cpp differs from that backup only by the unreleased LUT-from-files code (117 diff lines, all lut_*); not built, not shipped.
- 0.1.59 source: backups/hwcshim-0.1.59-clock2.cpp = 0.1.58 backup + the clock patch. The same clock sections were spliced into work/shim/hwcshim.cpp (LUT code untouched). The check_no_lut step does not apply to this source (it links the LUTs like 0.1.58).
- Build: out dir work/shim/out/clock2-20261205/, stripped hwcomposer.mtk_common.stripped.so md5 05c7a0b143791b8afaf4dee3d73101a2 (2031896 B). NEEDED liblog, libdl, libm, libc, no warnings.
- Zip: work/module/b1051c-eink-compat-v0.1.59.zip, 917546 B, md5 88f1ae9631979170588422289d37aaee, sha256 c7c287a3caf754bcc5cbbf87ad54d408dee12636e2498a8916931e3ccbcada61. Same 17 entries in the same order as 0.1.58; only the .so and module.prop differ (md5 63ca9873503527358522aaaf2547ebaf: version 0.1.59 / versionCode 60, one description sentence added, updateJson untouched). Built from the 0.1.58 zip contents, never from the module source dir. rom/updates and payload.json NOT edited.

## clock.bin "B1SLPCK2"
- Header 72 B little-endian: magic, seq u32, flags u32 (bit0 24h, bit1 rot90), off_s i32, off2_s i32, trans_s i64, fg u32 (R,G,B,A), hc u32 (halo colour R,G,B,A = page colour), box_x, box_y, box_w, box_h (box includes the halo padding), x0 (pen start), nglyph, hpad (40, informational), reserved.
- Glyph table as CK1 (16 B: ch, adv_q6, left = -hpad, w = advance + 2*hpad), then per glyph in table order two planes of w*box_h bytes: HALO first (glow 18 px stroke / 14 px blur twice + 6 px stroke, one 8-bit alpha, rendered by the app with the Scene numbers), then FILL.
- Shim draw: restore the saved box, composite all halos src-over in hc, then all fills in fg. Same-colour src-over is commutative, so it equals the app drawing glow + outline, and the app's own glow of "asleep since " continues into the halo without a seam (src-over, not max).
- Validation (clock_parse, pure function): magic, header length, seq, nglyph 1..16, box inside the page and box_h <= 512, x0 range, hpad 0..128, per glyph w 1..1024 / left / adv ranges, every plane size checked against the remaining length (size_t, no overflow), file length must equal the sum exactly (no trailing bytes). Any failure: log "ignored (reason)", draw nothing. CK1 path unchanged; file cap raised 1 MB -> 2 MB (CK2 is 304 KB for 24h, 416 KB for 12h).
- Bug found and fixed during the test: the first build read the planes fill-first; the replica comparison caught it before any real sleep with that build was judged.
- Cost at power-off: 2-14 ms per draw (CK1: ~1 ms). No allocation or IO there; locks untouched.

## App (Lock & Sleep 0.3.2, vc13, work/app/sleep-0.3.2.apk md5 6c36110f081603cf6a3818dc01da4a7b)
Clock.shimLevel(): versionCode >= 60 -> CK2, no plate; 49..59 -> CK1 + the small plate (code path unchanged); lower or disabled -> no time. Level is part of the frame signature. Preview with CK2 draws the sample with glow + outline.

## Rollback
Device backups: /data/local/tmp/hwc-clock2-pre.so.0158.bak (0eb63f24...), /data/local/tmp/module.prop.0158.bak (fe19ee7c...).

> **SUPERSEDED 2026-12-06:** do not swap the shim in place (breaks panel GC16 refresh until reboot). Install via `magisk --install-module <zip>` + reboot.

`setprop ctl.stop vendor.hwcomposer-2-3; cat /data/local/tmp/hwc-clock2-pre.so.0158.bak > /data/adb/modules/b1051c-eink-compat/system/vendor/lib64/hw/hwcomposer.mtk_common.so; cat /data/local/tmp/module.prop.0158.bak > .../module.prop; setprop ctl.start vendor.hwcomposer-2-3; setprop ctl.restart surfaceflinger` (the framework restarts and the screen sleeps for a moment). Then install sleep-0.3.1.apk (it writes CK1 again, which both shims read) or leave 0.3.2 (level 1 with module 59). Full: work/module/b1051c-eink-compat-v0.1.58.zip.
