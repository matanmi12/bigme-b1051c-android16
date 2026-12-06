# Result: eink-compat 0.1.60 on the tablet (2026-12-06 morning)

Run per docs/RUNBOOK-0.1.60-device.md. Evidence/logs: backups/device-20261206-morning/.
Method: runbook steps 0-8 by hand (LUT files pushed with plain adb push, not `inkognito.py luts --push`); in-place file install; ONE `adb reboot` (06:38:44 -> boot_completed 06:39:28).

## Before -> after
- eink-compat 0.1.59 (vc60) -> 0.1.60 (vc61). Other modules unchanged.
- shim .so md5 05c7a0b1... -> 52981fb95a299b73bb127839720e91a9 (module file and /vendor bind mount both). post-fs-data.sh md5 e8096311... as built.
- Icon pack versionCode 29931630 (unchanged, before and after). einkctl 0.16.0 vc79, sleep 0.3.3 vc14, einkui 0.4.11 vc36: unchanged.
- Rollback backups on device: /data/local/tmp/*.0159.bak (md5s 2742e404.., 63ca9873.., 05c7a0b1.. as the runbook expects).

## Evidence
- Drop box gone after reboot; /data/adb/b1051c/lut and /data/vendor/b1051c/color hold g_c001.rgb / g_c002.rgb, 786432 B each, sha256 b618749f... / e71c4c8f... (match pins).
- color/: root root 0644, dir 0755, label vendor_data_file for dir and both files. lut/ dir drwx------ adb_data_file (files inside are 0666, dir protects them).
- Shim log after the first frame (screen woken once with KEYCODE_WAKEUP, then KEYCODE_SLEEP; no taps):
  `hwcshim : lut: /data/vendor/b1051c/color/g_c001.rgb loaded`
  `hwcshim : lut: /data/vendor/b1051c/color/g_c002.rgb loaded`
  `colour tables: vivid=90 contrast=90 brightness=0 mode=4 levels=0/0 ok_sat=60(n20) tone=0 lut=-1 cal=0 gamut=1 lut_interp=1 conb6=1 path=3D-LUT (150 ms)` (no "(no stock LUT file)").
- Composer pid 1395 stable over 45 s, surfaceflinger pid 2021 stable; no tombstones; no FATAL/died lines for b1051c/hwcshim/composer; no "stock-LUT stage skipped".
- Accessibility setting byte-identical to pre-state; einkctl service present before and after.
- Lock & Sleep clock.bin / frame.rgbx present (re-written at boot 06:39).

## Differences / not verified
- The post-fs-data "installed from the drop box" log lines were NOT found in logcat (buffer/early-boot); installation is proven by the files instead (drop box removed, private store + color/ with correct sha).
- Intermediate step-5 check ("fallback look" lines) not seen: screen was dozing, no table build before the reboot. New shim was confirmed running by its CK2 clock log lines.
- Shim props diff vs pre-state: gc16_req 71322 -> 22372, standby 2 -> 1 (both are runtime-set by the apps/sleep state, not touched by me).
- avc: boot-time denials of `hal_graphics_composer_default` reading `system_prop` (comm OverlayEngine_0), none involving g_c00*/vendor_data_file/b1051c paths.
- Not checked: panel appearance (owner's by-eye check on the baseline color card), Lock & Sleep standby visual.
- No second reboot, no partition writes. Rollback not needed.
