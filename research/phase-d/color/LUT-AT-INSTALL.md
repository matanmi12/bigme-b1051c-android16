# Stock color LUTs at install time, not in the binary (2026-11-28)

Owner-approved order, step 3. Source, local builds and host tests only. Nothing published, pushed, released, no version
bump, no device access. The device steps at the end are **NOT executed**.

## Problem

`work/shim/hwcshim.cpp` compiled in `lut_data.h` (`kLutC001` / `kLutC002`, 2 x 786432 bytes from Bigme's
`/system/etc/g_c001` / `g_c002`). The shipped `hwcomposer.mtk_common.so` (Magisk module b1051c-eink-compat, in the ROM
zips and as a release asset) therefore carried Bigme data.

## Result

- The shim no longer contains the tables. It reads `/data/vendor/b1051c/color/g_c001.rgb` and `g_c002.rgb` (raw top-down
  RGB, 786432 bytes each, exactly the layout of the old arrays) at the first table build that wants the stock-LUT stage.
- Checks: exact size, SHA-256 against two pins in the shim (firmware B1051C_R_4.9.0). Anything else (missing, wrong size,
  wrong hash, short read, one file only) = that LUT is "not loaded": one `LOGW`, the stage is skipped, no crash.
  Retried at most every 10 s on a table build; when a file shows up, cached tables are discarded and rebuilt.
- When the files are present and right, every table is byte-identical to the build with the LUTs compiled in.
- Provided from the user's own tablet: `inkognito.py luts` (host) + module `post-fs-data.sh` (device).

## Where the stock data can be reached (verified)

| Place | Verdict |
|---|---|
| `/system/etc/g_c00x` on the running tablet | **Not there.** The GSI replaces `/system`. |
| Stock `system_<active slot>` in super | **Overwritten by the install** (it writes the GSI into `system_<slot>`, `cmd_install`). Unusable after install. |
| The other slot's system | Not reliably stock 4.9.0 (OTA history). Not used. |
| The installer's backup (`BACKUP_PARTS` includes the full `super`, made before anything is written) | **Yes.** Stock `system_<slot>` ext4 inside the dynamic partition. Reading it needs only the LP extents (`lp_partitions`, already in the installer) plus a small ext4 reader. Verified on the stock dump: the tables come out with the pinned SHA-256. |
| An extracted stock system image (`work/super/system_b.img`) | Yes, same reader (verified). |
| The two BMPs (`work/shim/lut/*.bmp`, or from any firmware dump) | Yes (verified: the BMP decode equals the old `lut_data.h` bytes). |

Ramdisk / boot image was considered as a carrier and rejected: it would change the boot-image classification and the kit
self-test, and cannot be tested without the device.

## Design

Host, `work/rom/release-src/inkognito.py`:

- `bmp_to_rgb`, `Ext4` (read-only, extents, htree-safe linear directory walk, depth > 0 trees), `luts_from_system`,
  `luts_from_backup` (system_<active slot> of `<backup>/super.bin`), `luts_check` (pinned SHA-256: refuses tables of another
  firmware, writes nothing), `luts_write`, command `luts`.
- `python inkognito.py luts (--backup FOLDER | --system-img FILE | --bmp-dir DIR) [--out DIR] [--push]`; the
  `flash-inkognito.sh/.bat` wrappers pass `luts` through. Needs no mtkclient. `--push`: `adb shell mkdir -p
  /data/local/tmp/b1051c-lut` and `adb push` of the two files (shell can write there, no root needed).
- `install`: right after the backup exists it saves the checked tables to `<backup>/color-luts/` (never fatal; a warning
  if it fails) and the closing text gets a step 3 "send them: `luts --backup <folder> --push`" before the one restart.
  `update`: prints a one-time hint for tablets that never had the files.

Device, `work/module/b1051c-eink-compat/post-fs-data.sh` (`lut_install`, every boot, idempotent):

1. Drop box `/data/local/tmp/b1051c-lut/g_c00N.rgb` (from adb push): verified (size + SHA-256, `sha256sum` as in
   `customize.sh`), copied to the private store `/data/adb/b1051c/lut/` (0700, survives module updates and ROM updates),
   drop box emptied. A wrong file is ignored and removed (log line).
2. Store -> `/data/vendor/b1051c/color/g_c00N.rgb` (root:root 0644, `restorecon`; the composer already reads
   `vendor_data_file`, same directory as `cal.lut`) when missing or different.
3. A damaged stored copy removes the destination file (never leaves a wrong file where the composer reads); fewer than 2
   valid files = one log line "stock-LUT stage skipped".

## Routes

| Case | What happens |
|---|---|
| 1. Fresh install from stock | `install` saves `<backup>/color-luts/` from the backup it just made. After Setup (USB debugging allowed anyway), the user runs `luts --backup <folder> --push`, then does the one restart that is already required. Until then the look is the fallback look. |
| 2. Update of an existing InKognito tablet | `/data` stays, so `/data/adb/b1051c/lut/` stays once it exists. A tablet from before this change has no files: run `luts` once (with `--backup`, `--system-img` or `--bmp-dir`) + restart. The update installer cannot read stock itself (it reads only the super head; the stock system is gone from the active slot), so it prints the hint. |
| 3. Magisk-app module update (zip alone) | The module cannot extract anything; its `post-fs-data.sh` only uses files the installer put there (store or drop box). If none: fallback + one warning. Files from an earlier push keep working across module updates. |

Possible later improvement (owner decision, not done): have `install` wait for adb after the first start and push the
files itself.

## Fallback cost: no stock LUT (files missing)

Measured with the host harness (`tests/lut_fallback_cost.py`; tables of the real shim code, panel model `color_cl2`).
Look = live defaults: gamut 1, lut_interp 1, vivid 50, ok_sat 60, contrast 50, brightness 50, mode 4.

- sRGB side, 64^3 lattice, OKLab dE x100 between with-LUT and without-LUT: **mean 7.0, median 5.9, p95 15.9, max 24.3**.
  The LUT is a large part of the look, not a fine tune: 97 % of the lattice changes by more than 8 codes.
- Black and white unchanged (0 / 255). Mid gray 133 -> 139 (lighter). Reds, greens, magenta lose the LUT's
  edge-pulling (pure red 249,0,24 -> 255,1,0; pure blue 0,2,255 -> 0,49,229, i.e. much less saturated blue).
  Skin (224,172,105) 255,129,0 -> 255,157,34 (less orange). Pastel pink 255,175,209 -> 255,185,195.
  Cream F7F4E7 255,242,166 -> 247,229,185 (the LUT's yellow push is gone; the page is less yellow).
- Predicted on the panel (`color_cl2`), with / without: mean C* of the 18 color-checker patches 9.7 / 8.3; skin 7.8 / 6.2;
  pastels 6.5 / 3.7 with L* 90.6 / 94.1 (pastels pale and bright); dark colors 9.7 / 8.2; gamut volume -1.3 %; neutral
  max dC vs off 1.5 / 3.7; separation of 12 hues 15.9 / 15.7 dE.
- The 0.1.55 look (gamut 0, lut_interp 0) loses about the same (mean 5.7; pastels C* 7.6 / 4.8).
- Summary: black-and-white text and layout are unaffected; colored content (covers, photos, pastels, skin) is clearly paler.
  A tablet without the files is usable, but it is not the look the owner chose.

## Tests (all pass)

- Shim host harness (extended: loads the LUTs from files via `--lut-dir`, defaults to `host/build/lutfiles` made from the
  private BMPs by `host/make_lutfiles.py`; no `lut_data.h`): `tests/test_lutfile_goldens.py`, 27 checks. All 16 goldens
  (12 original + 4 colorv2) reproduced **byte for byte** by the build with the LUTs loaded from files, release and
  ASan+UBSan harness. Missing / wrong-size / wrong-hash / one-file-only: fallback tables (different from the LUT tables,
  as documented), no crash, ASan clean; the block's SHA-256 equals hashlib (incl. padding edges); selftest with loaded LUTs.
- Note on the goldens: three colorv2 gamut=1 goldens (`today_gamut1`, `today_gamut1_li1`, `appdefault_gamut1`) were already
  stale before this change (4 / 9 / 19 bytes of +-1 LSB; they date from 16:09, the gamut speed-up from 18:01; `test_colorv2_patch.py`
  already reports 19 bytes). So the invariant is checked against `golden/prelutfile/` (tables from a harness built from
  `backups/hwcshim-pre-lutfile-20261128.cpp`, sha256 718b69de...): all 16 identical. The three stale goldens were not touched.
- Existing suites still pass: `test_colorv2_patch.py`, `test_colorv2_fuzz.py` (533 ASan/UBSan runs), `test_shim_textenh.py`,
  `test_port_vs_golden.py`. `lattice128/host/lat.cpp` and `textenh/shimtest/te_shim_host.cpp` (private tools) bind the
  compiled-in copies after the core (one line each).
- Installer: `dev-tests/test_inkognito.py` unit + cli (116 checks; new: BMP decode vs the pinned hashes, ext4 reader on the
  stock dump's super / the extracted system image / a made ext4 with a 300+ entry directory, refusals, CLI sources and
  errors, `--push` through the mock adb, the module step in a sandbox with the real hashes incl. wrong hash, short file,
  damaged kept copy, healing). sim (install -> update -> refused -> restore-stock -> readback error, on the simulated tablet; new checks: the install saves `<backup>/color-luts` with the pinned hashes, the update prints the hint): 29 passed, 0 failed.

## Build and verification

- `work/shim/build.sh` (new `OUT=` override and `check_no_lut.py`): fails the build when the binary is over 1 MB, contains a
  `kLutC00x` symbol, or contains any of 82 48-byte windows sampled from the stock LUTs (positive control: the old
  `out/hwcomposer.mtk_common.so` fails with 82 hits). `hwcshim.cpp` `#error`s if `lut_data.h` (which now defines
  `B1051C_LUT_DATA_LINKED`) is ever included. `stage_public.py` stages `check_no_lut.py` next to `build.sh`.
- Local build: `work/shim/out/lutfile-20261128/` (stripped 460 KB, was 2.0 MB; unstripped 771 KB). md5 `hwcomposer.mtk_common.so`
  136d7c5e5f7bced4e22a76077157da06, `.stripped.so` ac055144916d58dc24f2581e35cdc7fb. Independent search: 468 + 146 24-byte
  windows (every 1536 bytes of both LUTs) found in the old stripped .so (control), 0 in the new .so and stripped .so;
  `strings` finds no `kLutC`; the .so has the two file paths instead.
- `stage_public.py` safety: `research/phase-d/color/pipeline-v2/donor-raw/` and `work/rom/release-src-beta1-backup-*/` are in
  `SKIP_PATH`; a dry staging into a temp dir (deleted) shows 0 files from either.

## The owner's tablet: one-time copy (NOT executed)

Needs the new module (not built yet: version bump + release zips are the next step) so that `post-fs-data.sh` processes
the files; pushing first is harmless (they wait in the drop box).

1. Tablet running InKognito, USB debugging on, cable, `adb devices` shows `device`.
2. On the Mac, from `work/rom/release-src`:
   `/opt/homebrew/bin/python3.14 -I inkognito.py luts --bmp-dir ~/Desktop/Bigme/work/shim/lut --out /tmp/b1051c-luts --push`
   (alternatives: `--backup ~/Desktop/Bigme/BIGME_B1051C_system_dump`, or `--system-img .../work/super/system_b.img`;
   same two files, same hashes). Expect: two `sha` lines, then "Done. Restart the tablet ONCE".
3. Install the new module (module update from the Magisk app or via the ROM `update`), restart once.
4. Check: `adb shell su -c 'ls -l /data/vendor/b1051c/color/ /data/adb/b1051c/lut/ /data/local/tmp/b1051c-lut/'` (two files of
   786432 bytes in the first two, drop box empty or gone);
   `adb shell su -c 'logcat -d' | grep -E 'b1051c-compat|lut:'` (expect "installed from the drop box" once, and the shim's
   `lut: ... loaded` x2; the `colour tables:` line must not say "(no stock LUT file)");
   `adb shell su -c 'ls -Z /data/vendor/b1051c/color/'` (label vendor_data_file).
5. Rollback: remove `/data/vendor/b1051c/color/g_c00?.rgb` (look falls back, no crash), or reinstall the previous module.

Device-only open points: `sha256sum` and `/data/local/tmp` readable in `post-fs-data` on this ROM (the first is already
used by `customize.sh`; the second is the usual Magisk practice), the SELinux label after `restorecon`, and that the
look equals today's on the panel (the table is byte-identical on the host; a quick look at the baseline card is enough).

## What remains for publishing (not done)

Module version bump, build the module zip / ROM zips with the new shim, re-run `unit cli sim` on the assembled release, run
`stage_public.py` dry run, update the public repo's `shim/tools/make_lut_header.py` docs (the shim no longer includes a
header; building from your own firmware = `inkognito.py luts` or `check_no_lut.py` passes by itself), CHANGELOG / XDA text
("color lookup tables" wording, the new `luts` step), and remove the LUT-carrying files from any already published
release asset (the beta1 pre-release `.so` still has them: owner decision whether to replace that asset).
