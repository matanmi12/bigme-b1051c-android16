# Google apps built on the user's computer (step 4, 2026-11-28)

Status: implemented in sources and tests (unit, cli, sim). No device access, nothing published, no version bumped,
no release zip built. The published releases are untouched.

## 1. Architecture found

- GApps was NEVER inside the base system. The release had two images, `system.img` and `system-nogapps.img`, built by
  `tools/scripts/build-rom.py image [--no-gapps]` from the same GSI plus `/system/etc/inkognito` (payload). The only
  difference was one payload entry, the Magisk module zip `modules/60-b1051c-gapps-suw3.zip` (300 MB, ~132 MB zipped,
  a copy inside the image), which `--no-gapps` dropped.
- At first boot, stage 1 (`provision-stage1.sh`, `on zygote-start`) installs every `/system/etc/inkognito/modules/*.zip`
  with Magisk's installer (`install_module`, BOOTMODE=true), then reboots. So Google apps were a Magisk module (id
  `b1051c-gapps`) that happened to travel inside the image. Nothing needs to move: the change is only WHERE the module
  zip is built and how it reaches the tablet.
- The module (suw3) = our skeleton (META-INF, module.prop, customize.sh, post-fs-data.sh, system.prop,
  `Provision/.replace`) + files byte-identical to MindTheGapps-16.0.0-arm64-20260915_222150 (GmsCore, Phonesky,
  GoogleRestore, GoogleServicesFramework, SetupWizard, GmsOverlay, GmsSettingsProviderOverlay, and
  `libjni_latinimegoogle.so`) + five XML files that are subsets of MTG XMLs (made offline with `work/gapps/tools/trim_xml.py`).
- The installer writes the image offline over mtkclient and wipes userdata; the tablet is not running, so nothing can be
  pushed into /data during the flash. That is why the module cannot simply be "dropped" like the color tables.

## 2. Chosen design

1. **One published image, no Google bits.** `payload.json` no longer lists the gapps module (entry removed; the plain
   `build-rom.py image` output IS the old nogapps image; `--no-gapps` still works and is a no-op).
   `build-rom.py release` copies `release-src/gapps-module/` into the release and into `SHA256SUMS`. The existing
   code path for "only system.img present" produces one zip (no -gapps/-nogapps split).
2. **`inkognito.py` builds the module locally** (stdlib only, Python 3.8 ok):
   download the pinned MTG zip (https only) -> SHA-256 check (whole zip) -> per-member SHA-256 of every file used ->
   copy the 8 binaries unchanged, write the 5 XML subsets (embedded trimmer, same logic as `trim_xml.py`, own `indent()` for
   3.8) -> add `gapps-module/` skeleton (checked against the release `SHA256SUMS`) -> `SHA256SUMS` inside the module
   -> write `b1051c-gapps-<label>.zip` in the cache folder (written as `.part`, moved into place at the end; deterministic).
   Verified: a module built from the real local MTG zip is byte-identical to the shipped suw3 for every Google file and
   the Provision marker; the XMLs differ only in the header comment text ("Generated on your computer by inkognito.py").
   module.prop version is now `16.0.0-arm64-20260915-local1`, versionCode 5.
3. **Getting it onto the tablet (the same Magisk install the layer uses):**
   `python inkognito.py gapps` on a started InKognito tablet over adb: single-device checks, root (`adb root`, else
   `su -c`), probe (Magisk present, module already installed?, provisioned?), `adb push` to `/data/local/tmp`,
   `/data/adb/magisk/magisk --install-module` (the command the original GApps install used on the owner's tablet),
   check that `/data/adb/modules_update/b1051c-gapps/module.prop` exists, remove the temp file, restart.
   No system.img change, no change to stage 1/2 scripts.
4. **Flags.** `install --gapps` / `update --gapps` / `prepare --gapps`: build the module BEFORE anything is written
   (a failure stops with "Nothing on the tablet was changed" plus the options), flash as usual, then print the
   follow-up (`python inkognito.py gapps`). `--gapps-zip FILE` = a copy you downloaded yourself (same SHA-256 check),
   `--gapps-cache DIR`. `gapps --module FILE`, `--build-only`, `--reinstall`, `--reopen-setup`, `--dry-run`.
   `--variant` is now hidden and ignored when the release has one image.
5. **Cases.** Fresh install: `install --gapps`, then `gapps` when the first setup screen shows (module installed +
   restart: Google Setup Wizard replaces AOSP Provision because the device is not yet provisioned; same flow as before).
   Add later on a nogapps tablet: `gapps` (if Android setup is finished Google setup is not shown; `--reopen-setup`
   resets `user_setup_complete` / `device_provisioned`, like stage 2's deferred path does). Update of an existing
   gapps tablet: the module lives in /data/adb/modules and stage 1 only (re)installs modules listed in the new image, so it is
   left alone; `gapps` says "already installed, nothing to do" and does not download (`--reinstall` replaces).
6. **Failure handling.** Download/hash/space errors raise a Stop before the backup or any mtk call (state "local",
   tablet unchanged); on an interactive terminal the installer then offers "install WITHOUT Google now (type YES)";
   non-interactive: stop. A plain `install` never needs the network.

## 3. Pinned source

| Item | Value |
|---|---|
| Project / release | MindTheGapps 16.0.0-arm64, `MindTheGapps-16.0.0-arm64-20260915_222150` (published 2026-09-15) |
| Release page | https://github.com/MindTheGapps/16.0.0-arm64/releases/tag/MindTheGapps-16.0.0-arm64-20260915_222150 |
| Download URL | https://github.com/MindTheGapps/16.0.0-arm64/releases/download/MindTheGapps-16.0.0-arm64-20260915_222150/MindTheGapps-16.0.0-arm64-20260915_222150.zip |
| Size | 511,299,883 bytes |
| SHA-256 | `d60f550e4dc96606644fbbf886a9892d1391a607225e861ceaef27bd999bc6a3` (= published `.sha256sum` = GitHub asset digest, queried 2026-11-28 with `gh api`) |
| Per-member pins | 13 members (8 copied, 5 XML sources) in `GAPPS_PIN["files"]` of `inkognito.py`, hashes read from the verified zip |

The MTG whole-file SignApk signature was checked when the base module was made (release.x509.pem); the installer relies
on the SHA-256 pin (the signature check would need a signing library, not stdlib).

## 4. Swipe-typing library outcome

`system/product/lib64/libjni_latinimegoogle.so` (SHA-256 `41a39a74...5f33e0`, 1,112,352 B) IS in the official MindTheGapps
zip, so it comes from the same download and goes into the same module as before: swipe typing works with `--gapps`,
exactly as in the old gapps image. Consequence for the no-Google install: no swipe typing (as with the old nogapps
image), unless the user loads a library in HeliBoard. Possible later option (not done): a `--swipe-lib-only`
mode that downloads the same zip but builds a module with only the library; it still needs the 490 MB download.

## 5. What the user sees

`install --gapps`: "Google apps: MindTheGapps ... official source / pinned SHA-256 / downloading ... 10% ..." then
"downloaded and verified", "Building the module" (file list), the usual backup and confirmation (one extra line
"Google : not written now; the module ... is installed afterwards"), flash, and at the end the exact command to run once
the tablet shows its first setup screen. `gapps`: devices check, push, "Installing it with Magisk", restart, then
"Google setup appears after the restart". Cache: ~490 MB zip + ~290 MB module in `~/.inkognito-cache`
(`%LOCALAPPDATA%\InKognito-cache` on Windows); needs ~1 GB free (checked: 2x the pinned size).

## 6. Legal note

- The InKognito download no longer contains any Google binary: no GmsCore, Phonesky, GSF, Setup Wizard, GoogleRestore,
  overlays, and not the swipe library. The only Google-derived text in `gapps-module/` is none (module files are ours;
  the XML subsets are generated on the user's machine).
- The Google apps are proprietary (Google LLC); MindTheGapps repackages them and licenses ITS OWN files under GPL-2.0
  (per the project's statement, as cited in LICENSES.md). We do not mirror or redistribute MindTheGapps' release: the
  user's machine fetches it from the official GitHub release page, and we only publish the URL, version and SHA-256.
  This reduces our redistribution exposure; it is not legal advice and does not make the device certified. Docs
  (INSTALL, LICENSES, KNOWN-ISSUES, CHANGELOG) were updated accordingly. Do not assert any compliance status externally
  without review.

## 7. Tests

`dev-tests/test_inkognito.py`: `gapps_unit` (in `unit`), `gapps_cli` (in `cli`), sim additions. Fixture archive
and fake pin file are created per test run (file:// URL via the test hook env `INKOGNITO_GAPPS_PIN_OVERRIDE`, which is
the only way a non-https pin is accepted); no real download. Covers: real pin shape, XML trimming (4 modes + 3.8 indent
== ElementTree.indent), download, cache reuse, wrong hash, truncated file, unreachable source, non-https refusal, member hash
mismatch, missing member, leftovers cleaned, deterministic build, `--gapps-zip`, skeleton tamper, dry-run (no download, no mock
call), tablet side against the extended mock adb (root, adb root, su fallback, no Magisk, already installed, reinstall,
provisioned / `--reopen-setup`, failing Magisk install), install with a bad pin stops before adb/mtk, sim
`update --gapps` (bad pin writes nothing; good pin builds the module before the write, system_b unchanged).
Also fixed a stale old test (`# Stock colour` -> `color`). Run against a scratch copy of the v1.0 release folder with the
new installer and `gapps-module/` (`SHA256SUMS` regenerated).

## 8. Open / for the release

- The tablet side (`gapps` command: adb root/su, `magisk --install-module`, restart, Google setup replacing Provision) is only
  proven against a mock; the module itself equals the one that ran on the owner's tablet. Needs ONE real run (a fresh
  install + `gapps`, and `gapps` on an already-set-up nogapps tablet). Note suw3 README warns that a Setup Wizard
  appears on the next boot after install on a set-up tablet; `--reopen-setup` makes that explicit.
- Real download of the pinned URL was not exercised (by design); test it once on the owner's Mac with `gapps --build-only` and
  compare with `modules/b1051c-gapps-suw3.zip`.
- Build a new image (`payload` then `image`), then `release <name>`; update CHANGELOG ("Next release" heading), README/XDA
  text, `release-src` copies, the 2 GiB split logic is no longer used. XDA-POST.md (beta1 draft) still describes two downloads.
- `work/rom/modules/b1051c-gapps-suw*.zip` stay private (Google binaries; stage_public already skips `modules`).
- GitHub release assets of beta1 (old gapps zips) still contain Google files; removing them is a separate owner decision.
