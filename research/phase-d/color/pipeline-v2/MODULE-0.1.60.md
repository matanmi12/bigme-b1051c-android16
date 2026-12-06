# eink-compat 0.1.60 module package (stock color tables loaded from files) - 2026-12-05 night

Status: built and tested on the host only. NOT installed on the tablet (no adb was used), NOT published, nothing pushed.
Device step: docs/RUNBOOK-0.1.60-device.md (next morning). Design: research/phase-d/color/LUT-AT-INSTALL.md.

## What it is
0.1.59 (live) + "LUT-from-files": the shim no longer contains Bigme's two stock color tables (g_c001 / g_c002). It reads
`/data/vendor/b1051c/color/g_c00{1,2}.rgb` (786432 B each, pinned SHA-256) at run time; the module's `post-fs-data.sh`
(`lut_install`) puts them there from a drop box / private store. Without the files the stock-LUT stage is skipped (paler colors,
one log warning, no crash). Everything else is 0.1.59.

## Source decision (task 1)
`work/shim/hwcshim.cpp` (sha256 962e53a5...) was diffed against `backups/hwcshim-0.1.59-clock2.cpp` (sha256 4c751223...):
5 hunks, 109 changed lines, every one of them LUT-from-files:
- (a) LUT-from-files: `#include "lut_data.h"` replaced by a comment + `#error` guard (B1051C_LUT_DATA_LINKED); new block after the
  colour code (paths, two SHA-256 pins, `lut_sha256`, `lut_load` with 10 s retry, `lut_wanted`); `process_px` uses `g_lut_c1/c2`
  (NULL = stage skipped); `build_tables` calls `lut_load()` and invalidates cached tables when a LUT arrives; the
  "colour tables:" log line gains "(no stock LUT file)".
- (b) con_b6 and clock2 (CK2 "B1SLPCK2"): present, and byte-identical to the shipped 0.1.59 backup (no hunk touches them).
  0.1.59 backup vs 0.1.58-conb6 backup is the clock patch only (172 diff lines), as MODULE-0.1.59.md says.
- (c) anything else: none found. No own-color-stage code, no skip-copy knob code beyond the old `perf` instrumentation that
  0.1.59 already has, no color_threads/turbo change, text enhancement default unchanged (0.1.59 behavior). The working file was
  therefore clean and was copied unchanged: `backups/hwcshim-0.1.60-lutfile.cpp` (sha256
  962e53a57cc50fc43c8827abd0e860f7d16c07245c812275c9770797c446178a). The build used that backup file (copied to
  work/shim/out/0.1.60/src/hwcshim.cpp next to build.sh and check_no_lut.py, which are also kept there).

## Module scripts (task 2)
Diff of `work/module/b1051c-eink-compat/*` against the files inside the 0.1.59 zip:
- post-fs-data.sh: pure addition of the `lut_install` block (comment + LUT_ROOT/LUT_* vars + `lut_ok` + `lut_install` + the call;
  39 added lines after the `sp` lines of line 49). Carried over unchanged.
- module.prop: the source dir still has 0.1.58; NOT used. The 0.1.60 module.prop = the 0.1.59 zip's file with version=0.1.60,
  versionCode=61 and the requested sentence appended to the description; updateJson unchanged.
- customize.sh, service.sh, sepolicy.rule, META-INF, system/*: identical to the zip. customize.sh (device guard: mt6877 +
  lm3630a + vendor incremental mp1V15125 + vendor HWC sha256) unchanged and still guards a zip install. sepolicy.rule already
  lets the composer read vendor_data_file.

## Build (task 3)
`OUT=work/shim/out/0.1.60 bash work/shim/build.sh` (NDK 26.3.11579264 clang++, `--target=aarch64-linux-android30 -std=c++17 -O2 -g
-fPIC -shared -fno-exceptions -fno-rtti -nostdlib++ -fvisibility=hidden -Wall -Wextra ... -Wl,-z,now,relro`; no `-I work/shim`
needed, no lut_data.h). No warnings printed. NEEDED liblog, libdl, libm, libc; HMI exported.
- stripped (in the zip): 461496 B, md5 52981fb95a299b73bb127839720e91a9, sha256 11b911a523c2d4c64b9b82fb21ea70c9cf7c7ffe45efc0b5376fd1d01e164b9e
- unstripped: 776432 B, md5 13ee48097a2222b6b513d4998c8309d2, sha256 1d2fc2f496f68a4f443c41113af01b362cc6b733379f6cfd9ffa5bafa567a502
- Reproducibility: building from work/shim/hwcshim.cpp (same bytes, other path) gives the same stripped md5 (the unstripped file
  differs by DWARF path only).
- check_no_lut.py (run from work/shim so it finds lut/*.bmp): both files ok, 82 LUT windows searched, none found; the stripped
  .so inside the zip: ok, 82 windows, none. `strings | grep kLutC`: 0. (The build.sh run from the temp dir said "0 windows
  searched" because it could not see the BMPs; the real check was re-run from work/shim.)
- Positive control, the 0.1.59 .so (2031896 B, md5 05c7a0b1...): FAIL as required ("> 1000000 bytes" and "82 LUT byte windows found").

## Tests (task 4), all against this source
Harness extracted from backups/hwcshim-0.1.60-lutfile.cpp (sha 962e53a5...). The only edit to test tooling: a `--conb6` flag
added to host/harness.cpp and host/harness_prelutfile.cpp.txt (the harness had no way to set con_b6; goldens predate it and are
con_b6 = 0; original saved as backups/harness-pre-conb6flag-20261205.cpp). No golden was edited.
- tests/test_lutfile_goldens.py: 27 passed, 0 failed (16 goldens byte-identical to the pre-lutfile build with LUTs from files,
  release + ASan/UBSan; missing / wrong size / wrong hash / one file: fallback, no crash; SHA-256 padding edges; selftest).
- tests/test_colorv2_patch.py: RESULT ok. It still reports the 3 known stale gamut=1 goldens (4 / 9 / 19 bytes, +-1 LSB), as
  documented in LUT-AT-INSTALL.md; not caused by this change.
- tests/test_colorv2_fuzz.py: 533 ASan/UBSan runs, 0 failures.
- textenh/shimtest/test_shim_textenh.py: ALL OK (95 filter cases bit-exact, 613 incremental passes).
- tests/test_port_vs_golden.py: RESULT ok (all tables byte-exact).
- Live-defaults comparison (new, not persisted as a golden): a harness built from backups/hwcshim-0.1.59-clock2.cpp (LUTs compiled
  in, `harness_prelutfile.cpp.txt`) vs the 0.1.60 harness loading the files from host/build/lutfiles (same two SHA-256 as
  backups/b1051c-luts-20261206/). 15 cases, 15 byte-identical (768 KiB 3D tables / 256 B 1D): live defaults (gamut 1,
  lut_interp 1, vivid 50, ok_sat 60, contrast 50, brightness 50, con_b6 1, mode 4), modes 0-6 incl. Comic mode 2 (g_c002),
  con_b6 0, gamut 0 + lut_interp 0, lut 0, other brightness/contrast, off, appdefault. The cases differ from each other, so the
  comparison is not vacuous. Script: scratchpad only (cmp.py); smooth 1 / vivid_fast 1 act on the commit path, not on the table.
- Installer / module sandbox: `dev-tests/test_inkognito.py luts` (with TEST_REL = release-src): 31 passed, 0 failed, including the 7
  `module:` checks on the real `lut_install` (no files, good drop box, healing, wrong hash, damaged copy, short file) which
  read work/module/b1051c-eink-compat/post-fs-data.sh = byte-identical to the one in the 0.1.60 zip (cmp checked).
  `unit` ran 112 PASS, 0 FAIL, and then stopped in its `luts` part only because TEST_REL was unset; `cli` and `sim` were NOT run
  (they need an assembled release folder with kit/).
- clock2: there is no persisted host test for clock.bin (the 0.1.59 test harnesses were temporary). The clock code is textually
  identical to 0.1.59 (no diff hunk in clock_parse / clock_draw_locked), so the 2026-12-05 checks in DEVICE-LOG-20261205-clock2.md
  carry over; not re-run.
- Side effect to know: the installer test briefly rewrites work/rom/release-src/gapps-module/module.prop and restores the same bytes
  (only its mtime changed, now 22:24 on 2026-12-05). Nothing else in release-src was written (no __pycache__).

## Zip (task 5)
work/module/b1051c-eink-compat-v0.1.60.zip, 102809 B, md5 0464fb994ac97b3731058af976a5f209, sha256
f5301fc9aa10161699d48cfc46d6ad5d83f66ce7fcd023311a6d627eae2170dd. `unzip -tq` clean.
- Same 17 entries, same order, same names, modes (0755 scripts/einkd, 0644 rest) and per-file compression as the 0.1.59 zip,
  assembled from the 0.1.59 zip's entries (python zipfile, copy of each ZipInfo). Three entries differ: the .so (stripped 0.1.60 build),
  post-fs-data.sh (md5 e809631126c295a1fdaf5ede04ea2901, 10044 B, sha256 da6d520e...), module.prop (md5
  9e25e90f353bbd9defca315cc9e8892e, 8643 B). `diff -r` of the extracted trees shows exactly those three; the other 14 are identical.
- `sh -n` ok on post-fs-data.sh, customize.sh, service.sh, update-binary, system/bin/phh-su.
- The size drop (917546 -> 102809 B) is the removal of the 2 x 768 KiB tables from the .so.
- NOT done: work/rom/payload.json, work/rom/updates/*.json, release-src, public repo (another agent works there; publishing needs the owner).

## LUT files (task 6)
`python3 -I inkognito.py luts --bmp-dir work/shim/lut --out backups/b1051c-luts-20261206` (no --push) from work/rom/release-src, rc 0:
- backups/b1051c-luts-20261206/g_c001.rgb 786432 B sha256 b618749fb44c40ec6c389055987e7f8401720c902bbcdad4db5c41343dfa8a8f
- backups/b1051c-luts-20261206/g_c002.rgb 786432 B sha256 e71c4c8fc34b66a41f3123e53cd332a86a1ce177089d39ae1614808741a37ebb
These equal the pins in the shim (checked by decoding the byte arrays of kLutSha) and the two `want=` pins in post-fs-data.sh, and
the files the host harness used. Bigme data: stays in backups/, never staged or published.

## NOT verified
- Anything on the device: that `sha256sum` and `/data/local/tmp` are usable inside post-fs-data on this ROM, that `restorecon`
  gives vendor_data_file, that the composer (u:r:hal_graphics_composer_default:s0) can open the new `color/` directory (cal.lut in the
  same directory is the precedent), the look on the panel, boot timing of lut_install (about 4 sha256 of 768 KiB).
- That the new .so loads on the tablet at all (same toolchain and flags as 0.1.59; 0.1.59 itself was rebuilt byte-identical, but this
  binary was never run). No ARM execution happened; the host harness runs the table code on x86/arm64 macOS, not the Android binary.
- The fp behavior of the Android build vs the host harness (the table code is compiled with clang -O2 for aarch64 in both cases of
  0.1.59 / 0.1.60, the host goldens already agreed with the device builds before).
- Pixel-level same look on the panel (no deterministic on-device table dump exists in the shim).
- cli/sim installer suites, clock.bin on this build.
