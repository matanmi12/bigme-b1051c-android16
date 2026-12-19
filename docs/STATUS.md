# Project status — Bigme B1051C Pro → Android 16 (updated 2026-12-19)

Plan: `~/.claude/plans/pasted-content-id-25ff-bigme-mellow-sutton.md` (approved; **Revision 2** at its top).
Phase C procedure: `docs/PHASE-C-RUNBOOK.md`. Key evidence: `research/hidden-verity-warning-2026-10-17.md`,
`research/codex-recovery-2026-10-17/RECOVERY.md`. Day-by-day log: `research/phase-c/settings-changes.log`.
Feature plan: `docs/ROADMAP.md` (waves 0–8 → soak → Phase E ROM); owner test log: `docs/FEATURE-TESTS.md`.

## 2026-12-19 — eink-compat 0.1.67-rc1 (vc 72) LIVE on the tablet, NOT PUBLISHED

- Shim lab12 (`work/shim/lab12/`, source ef31c5c8…, .so aefb7efa…; diff `lab11-to-lab12.diff`, 116 lines): idle arming (the settled-refresh helper thread repeats the GPU self-test on the retained client target, no extra panel commit) + the expected strategy-A `wrap attempt … FAILED rc=-22` line demoted from E to I.
- Test zip `work/module/test/b1051c-eink-compat-v0.1.67-rc1.zip` (9d71b86a…) = shipped 0.1.66 zip with only the shim and module.prop changed (no updateJson). Installed over rc4 with one `adb reboot`; the tablet never ran vc 71.
- Verified on the tablet (`research/phase-d/gpu-roadmap-20261208/runs/20261219-133627-rc1-0167-install/`): static-screen arming 0.50 / 0.48 / 0.48 s (was 20–50 s), self-tests #2 and #3 from the helper thread, no panel commit between the first self-test and ARMED; GPU live after boot, gpu_block 0, gpu_cap 1 (read as root; reads empty without root), no new tombstones, no guard trip.
- NOT verified: the E→I demotion on the device (no failed probe was logged on this boot; the string is in the binary). Not investigated: one "audit: rate limit exceeded" kernel line naming hwcshim-gpu early in boot.
- Host checks: color output identical to lab11 over 91,500 commits and to 0.1.65 over 72,000; idle-helper scenario test passed. lab12 is not yet copied into `work/shim/hwcshim.cpp`.
- **Final 0.1.67 (vc 73) BUILT, NOT PUBLISHED, NOT INSTALLED** (owner: ship as eink-compat 0.1.67 in ROM pack "InKognito 1.3" + Magisk update, one tag v1.3-20261219; publishing needs a separate OK). `work/module/b1051c-eink-compat-v0.1.67.zip`, sha256 566079ad74669c0145986828b823b1e11a77ca7abd1f3bd43be13e38caff23f9 (sidecar `.sha256` next to it and in `release/`). = rc1 zip entry by entry (shim .so aefb7efa… identical to the tablet-verified one) with only module.prop changed: version 0.1.67, versionCode 73, updateJson restored as in 0.1.66, description without "rc". Diff vs 0.1.66 zip: module.prop + shim .so only.
- Update-channel drafts (live files untouched): `work/rom/updates/b1051c-eink-compat.json.proposed` and `.md.proposed` (0.1.67 / vc 73, tag v1.3-20261219); stale 0.1.66 drafts renamed `*.proposed.bak-20261219-superseded`.
- Source sync: `work/shim/hwcshim.cpp` = lab12 (ef31c5c8; was lab11 1eb7bd9c, backup `hwcshim.cpp.bak-20261219-pre-0167`), new `work/shim/release/hwcshim-0.1.67.cpp` (= lab12); module source dir `work/module/b1051c-eink-compat/` module.prop + shim .so now identical to the final zip (backups `*.bak-20261219-pre-0167`).

## 2026-12-19 — InKognito 1.3 ROM pack BUILT (v1.3-20261219), NOT published, NOT flashed
- Name (owner): `InKognito-B1051CPro-v1.3-20261219`, tag v1.3-20261219 (also carries eink-compat 0.1.67 as the Magisk update); Settings > About build number "InKognito 1.3 (TrebleDroid 16, BP2A.250605.031.A3)". Magisk update v1.2-20261214 stays as is.
- **ROM zip:** `release/InKognito-B1051CPro-v1.3-20261219.zip`, 1112888433 B, sha256 7ce3f7fe49cafc811700c8813eae5f7187b9363a7c27f3a3183b10945e9a7efa (matches the `.sha256` sidecar); system.img f2f79fed… (e2fsck clean). Inside the image: eink-compat 0.1.67 (zip 566079ad…, vc 73), einkctl 0.16.11 (838e9d9c…), VERSION = the new name. Release dev-tests: **169 passed, 0 failed**.
- Module zip text fix: module.prop description said "…about 0.5 s after boot…", now "…in about 0.5 s instead of 20-50 s…"; zip rebuilt entry by entry (17 entries, only module.prop differs), new sha256 566079ad74669c0145986828b823b1e11a77ca7abd1f3bd43be13e38caff23f9 (was 224d86b8…; old zip `.bak-20261219-pre-text`), shim .so still aefb7efa…. Copy also in `release/`.
- Sources: work/rom/payload.json (version, module 0.1.67 566079ad, einkctl 0.16.11 838e9d9c) and release-src (inkognito.py, README, INSTALL, XDA-POST, KNOWN-ISSUES, CHANGELOG with a 1.3 entry since 1.1, credits/LICENSES): backups `*.bak-20261219-pre-1.3` (the `*.bak-20261219-pre-1.2` ones are the state before this morning). build-rom.py does not read `work/rom/updates/`; the live updateJson files are untouched, `*.proposed` still to be applied at staging time.
- Old payload moved to `work/rom/out/payload-v1.1-pre-1.3-20261219`; `work/rom/out/v1.1` untouched; new `work/rom/out/payload`, `work/rom/out/v1.3`.
- Drafts: `release/RELEASE-NOTES-v1.3-20261219.md`, `docs/PUBLISH-v1.3.md` (NOT EXECUTED). Staging dry run: `work/stage-public-20261219/`.
- Not tested: clean install of the ROM pack, `install --gapps`; the release candidate 0.1.67-rc1 (byte-identical display library) ran one day on one tablet as an update; the final 0.1.67 zip (module.prop text only) was never installed; the faster GPU start was measured, the log-level change was not observed. Nothing pushed, nothing sent anywhere.


## 2026-12-19 — private main sources synced to what shipped in 0.1.66
- work/shim/hwcshim.cpp (8356a242 → 1eb7bd9c = lab11) + dither_mask255.h (4ce04a73), gen_mask_header.py (a193d4c4), bn255cfa_a4.r8 (62810892) copied from work/shim/lab11; work/einkd/einkd.c (b2e007aa → d4c03d15 = lab-guard2). Staged public tree verified equal to both before syncing. No code unique to the old copies (older versions only).
- Module source dir work/module/b1051c-eink-compat: bin/einkd, module.prop, post-fs-data.sh, shim .so now byte-identical to the shipped zip (099f5af7); extra file left: module.prop.bak-20261206-pre-0160.
- Backups: hwcshim.cpp / einkd.c `.bak-20261219-pre-sync` next to each, module dir copy `b1051c-eink-compat.bak-20261219-pre-sync`. New: work/shim/release/hwcshim-0.1.66.cpp (= lab11; release/ holds versioned snapshots, last was 0.1.65).

## 2026-12-14 — v1.2-20261214 PUBLISHED (Magisk update; owner: "עדכן את STATUS.md ואז נפרסם כעדכון Magisk")

- Release https://github.com/matanmi12/bigme-b1051c-android16/releases/tag/v1.2-20261214 , Latest, tag → main 59b822b (fast-forward from b89cdd9). No ROM zip; ROM stays v1.1-20261206.
- Assets (GitHub digests = local): b1051c-eink-compat-v0.1.66.zip 099f5af7…f484 (vc 71; rebuilt 14.12, only module.prop text: GPU on by default with 0.16.11, pen default Fast; pre-text zip kept as `.bak-20261214-pre-text`), einkctl-0.16.11.apk 838e9d9c…ab56 (same signing cert as 0.16.0), + .sha256 files. updateJson on main = 0.1.66 / vc 71, zip URL 200. Buy Me a Coffee line + .github files intact.
- Body = release/RELEASE-NOTES-v1.2-20261214.md from line 6 (Blend tile lines corrected before publishing: the tile was removed in 0.16.8).
- Full stage_public sync, with staged-only overrides: shim/hwcshim.cpp = work/shim/lab11 (+ dither_mask255.h, gen_mask_header.py, bn255cfa_a4.r8 = our void-and-cluster mask, credited in CREDITS), einkd/einkd.c = work/einkd/lab-guard2, module.prop + post-fs-data.sh from the shipped zip. The private work/shim/hwcshim.cpp, work/einkd/einkd.c and module source dir (0.1.64) were stale vs what shipped: **resolved on 2026-12-19** (see the entry above).
- stage_public.py: new raw-device-dump filter (name + content rules under research/; caught two 13.12 drain-check dumps listing the owner's apps BEFORE any push) and a docs/PUBLISH-*.md rule. Side effect: this push deleted 11 previously public dumpsys display/SurfaceFlinger files.
- Trap: `gh release create --target <sha>` fails (422) when the sha is not on GitHub yet; push first, then create. This time main was live ~1 min before the asset existed.
- Tablet (rc4 vc 70) will be offered vc 71 by Magisk: text-only change.

## 2026-12-07 → 12-14 — eink-compat 0.1.66 (GPU switch, finger/pen scroll modes) + einkctl 0.16.11: BUILT, LIVE on the tablet as rc4, NOT PUBLISHED

- **Public today (unchanged since 6.12):** tag `v1.1-20261206`, eink-compat 0.1.60, einkctl 0.16.0. 0.1.61–0.1.65 were never published; 0.1.66 includes them all.
- **Tablet now:** module 0.1.66-rc4 (vc 70) + einkctl 0.16.11 (vc 90), GPU on at 683 MHz boost. Installed 13.12 (run dirs `research/phase-d/gpu-roadmap-20261208/runs/20261213-155602-rc3-install/`, `…/20261213-164416-rc4-install/`). einkctl prefs backups: `/data/adb/b1051c/backup-einkctl-20261209-1442/`, `backups/einkctl-prefs-20261209-1442/`.
- **Release candidates (host, sha prefixes):** `work/module/b1051c-eink-compat-v0.1.66.zip` (635d11c0…, vc 71 = rc4 + module.prop with updateJson/changelog), `work/app/einkctl-0.16.11.apk` (838e9d9c…). Drafts: `work/rom/updates/b1051c-eink-compat.{json,md}.proposed` (zipUrl `TAG-TBD`), `work/rom/payload.json.proposed` (module 0.1.66, einkctl 0.16.11; only needed for a ROM rebuild).
- **What 0.1.62–0.1.66 bring:** vendor 120 ms scroll wait removed (`scroll_wait_ms 0`, ~25–30 upd/s instead of 6); tear fix `ct_snap`; faster color pass (~10 ms instead of 18); mask dither `smooth 2` default; blue-cusp fix `gamut_scan`; optional GPU color pass (`gpu_cap 1` capability prop; einkd raises the GPU clock only around input, `persist.b1051c.gpu_boost` 20 = 683 MHz); pen triggers fast scroll; separate finger/pen scroll modes Off/Clean/Fast/Extreme, global + per app (`vendor.debug.b1051c.scroll_finger` / `scroll_pen`); einkd composer-crash guard (guard2: trips only when a NEW composer pid replaces a vanished one; log `/data/adb/b1051c/einkd-guard.log`).
- **einkctl 0.16.5 → 0.16.11:** GPU switch (Motion tab "Rendering" chip + QS tile "GPU"), default ON (0.16.9), unavailable without `gpu_cap` (0.16.10: "Needs module 0.1.66 or newer"), blocked state after a display crash (0.16.7); finger/pen scroll rows; editable light/color presets + unlimited custom presets; Blend always on, Blend tile removed (0.16.8); slider slot renamed "Manual", id still `custom` (0.16.11).
- **Owner decisions:** CPU+GPU in one zip with a switch; GPU default ON; boost 683 MHz "for now" (battery run 11.12: CPU 824 mA @32.6 upd/s vs GPU 683 773 mA @24); pen default Fast; pen hover boost stays; Blend always on; "Use global" wording in per-app rows.
- **Verified on the tablet:** guard fix across `adb reboot` and power-menu reboot (GPU stays on); gpu_cap; prefs migration; owner hands-on checks OK (blue ramp, scroll modes, GPU switch, presets, pen). Drain check 13.12: no GPU-specific drain found (`runs/20261213-115625-drain-check/`).
- **Known / not done:** GPU arming slow on a static screen (20–50 s; fix later = idle-triggered self-test); guard never tested with a real composer crash (never test by killing the composer); 8 cosmetic `wrap attempt … rc=-22` E lines at arming (demote in the next shim build); avc denials from libEGL init in `hwcshim-gpu` (no effect, no sepolicy change); unexplained Regal+pen flicker report; SIGKILL of einkd during a Clean scroll would leave `wait_ms 0` until reboot; long pen sessions and true screen-off average not measured; stale Blend spec in `sysui_qs_tiles` (harmless).
- **Next (owner 14.12):** publish 0.1.66 as a Magisk update (no ROM rebuild). Still untested from earlier releases: clean install of v1.1, `install --gapps`.

## 2026-12-06 — InKognito v1.1 PUBLISHED (owner's explicit OK: "publish everything as is")

- Release `v1.1-20261206`, regular, Latest: https://github.com/matanmi12/bigme-b1051c-android16/releases/tag/v1.1-20261206 . Public main = b89cdd9 (fast-forward from abc8336); temporary remote branch deleted.
- Assets (GitHub digests match): ROM zip f172ad3c…23cc (1112746281 B), b1051c-eink-compat-v0.1.60.zip f5301fc9…70dd, HeliBoard-4.2-source.tar.gz 2ce8ea0e…4271, plus .sha256 files. updateJson on main says 0.1.60 / vc61, asset URL returns 200.
- Upload trap: `gh release create` with the 1.1 GB zip failed twice with HTTP 408 (and deletes its draft). What worked: create the release as a draft with the small assets, upload the big zip with `curl --http1.1 -T` to uploads.github.com (retry), then PATCH draft=false + make_latest.
- Release body differs from release/RELEASE-NOTES-v1.1-20261206.md in two lines (stale "not yet on a tablet" sentence corrected; table row closed). The same stale sentence shipped in CHANGELOG.md line 60 inside the zip and the commit; fixed in the private source after release.
- Owner decisions: icon wording in LICENSES/CREDITS approved as written; icon look-alikes published as they are, no redraw planned.
- Never push local branch prep-v1.1-20261206 (212a775) of the public clone.
- Untested: clean install of v1.1, `install --gapps`. Next: owner posts on XDA (work/rom/release-src/XDA-POST.md).

## 2026-12-06 morning — device step done, docs finalized, v1.1 rebuilt and re-committed, STILL NOT PUBLISHED
- **Device step done:** eink-compat 0.1.60 installed as an update on the owner's tablet (one reboot); both color tables loaded from files (sha256 matched the pins), composer stable, no related SELinux denials. Details: `docs/RESULT-0.1.60-device.md`. The owner looked at the panel: color "pretty much identical" to 0.1.59; accepted. That is ONE tablet, update path only: a clean install of v1.1 and `install --gapps` remain untested.
- **Docs:** the morning-check placeholder lines were replaced with a short statement (module 0.1.60 checked on one tablet as an update from 0.1.59; clean install and `--gapps` untested) in release-src README/CHANGELOG/KNOWN-ISSUES/XDA-POST and the release notes. Backups in `work/rom/release-src-bak-20261206-final/`.
- **Privacy fix:** a private package of the owner's second accessibility service had reached the staged STATUS.md and the first local commit (not pushed). `tools/scripts/pii_scan.py` (kind `owner_app`) and `tools/scripts/stage_public.py` (generic redaction, case-insensitive) now cover it; the private STATUS keeps the original text. Local commit 212a775 and branch `prep-v1.1-20261205` must NEVER be pushed (see `docs/PUBLISH-v1.1.md`).
- **Final build:** `release/InKognito-B1051CPro-v1.1-20261206.zip` 1112746281 B, sha256 f172ad3c96aad35e3257b7036e63b840af8ee790149922ded7bff943eb9b23cc (system.img d1dbe91eca61f776... unchanged; module zip f5301fc9...; HeliBoard tarball 2ce8ea0e...). Superseded zips kept as `.old-night1` / `.old-night2`. Public clone: new branch `release-v1.1-20261206` from main abc8336, one commit (hash in `docs/PUBLISH-v1.1.md` of the private tree), NOT pushed.
- **Still open (owner):** (1) LICENSES/CREDITS icon wording; (2) icon look-alikes and the calendar page geometry (research/ICONS-INKOGNITO.md); (3) publish go/no-go and order (docs/PUBLISH-v1.1.md). Not tested: clean install of v1.1, `install --gapps`, icons on a flashed image, DPI reset path.

## 2026-12-06 night — v1.1-20261206 built and staged, NOT PUBLISHED
- **Built (host only, no device, nothing pushed/uploaded):** `work/rom/payload.json` = v1.1-20261206: eink-compat **0.1.60** (`work/module/b1051c-eink-compat-v0.1.60.zip`,
  f5301fc9aa10161699d48cfc46d6ad5d83f66ce7fcd023311a6d627eae2170dd, vc 61, color tables from files), icons module 0.1.10-rom1 (643179515719055c; payload dest renamed to
  `modules/50-b1051c-icons-v0.1.10-rom1.zip`, nothing read the old name), InKognito icon pack `-lc` (038dd25035b280a7), einkctl 0.16.0 (42dc3b9a), Lock & Sleep 0.3.3, einkui 0.4.11.
  Backup `payload.json.bak-20261206-pre-0160`. Old `out/payload` -> `out/payload.old-20261205`, old `out/v1.1` -> `out/v1.1.old-20261205`.
- **Artifacts (`release/`):** `InKognito-B1051CPro-v1.1-20261206.zip` 1112746223 B, sha256 ab2f3a2833c1299f475d208e2bfe2c93d7882f1b497f0683efe7de5e97fcb2ca (system.img d1dbe91eca61f776...);
  `b1051c-eink-compat-v0.1.60.zip` (byte-identical to the work/module zip); `HeliBoard-4.2-source.tar.gz` (2ce8ea0e..., same file v1.0 attached); `RELEASE-NOTES-v1.1-20261206.md`.
  The stale `...20261205.zip` is still there beside them (not a release). (That night zip was superseded the next morning, see the 2026-12-06 morning entry; its docs had morning-check placeholder lines.)
- **Checks run:** build-rom payload scan clean; image built and read back; release step dev-tests 169 passed; inkognito.py py_compile + `--help` ok; every payload src exists with matching sha; LUT-window scan
  (82 windows of Bigme's tables, raw + hex/decimal text forms) over the unpacked release, system.img (raw), the payload dumped from system.img and all zips/apks inside: 0 hits (positive control: the 0.1.59 module zip hits);
  `work/shim/check_no_lut.py` ok on the 0.1.60 .so and on the staged hwcshim.cpp; pii_scan --strict (owner_app..gmail) 0 hits on the unpacked release and on the staging tree `work/stage-public-20261206`.
- **Docs:** CHANGELOG, INSTALL (section 11: prominent note for existing users, `luts` command), KNOWN-ISSUES, README, XDA-POST (was still a beta 1 draft; now 1.1), CREDITS, LICENSES (icon wording), updates json/md 0.1.60 (v1.1-20261206 asset URL).
  Backups `*.bak-20261206-docs` next to each. No icons update json exists (icons module has no updateJson).
- **Real behavior vs what the docs say about the color files:** installer `install` saves `<backup>/color-luts` (never fatal) and tells the user to run `luts --backup ... --push`; `luts --push` writes to the drop box `/data/local/tmp/b1051c-lut`; the module's post-fs-data `lut_install` (next start) verifies size + SHA-256, keeps a copy in `/data/adb/b1051c/lut` and installs `/data/vendor/b1051c/color/g_c00N.rgb`. Without files: one log line, stock-LUT stage skipped. The installer text says "a little less saturated", INSTALL says "pastels and skin tones are paler"; the docs now say paler. `update` makes only a 1 MiB super head, so its backup cannot supply the tables.
- **Untested:** the 0.1.60 module on the tablet (morning runbook), a clean install of this build, `install --gapps`, the icons on a flashed image, the DPI reset path.
- **Open owner decisions:** (1) icon look-alikes (Photos / Play Store / Settings gear / Lock & Sleep look like Bigme's) and the calendar page geometry shared with Bigme's glyph (research/ICONS-INKOGNITO.md); (2) the new LICENSES/CREDITS wording about the icons (old text said extracted Bigme icons; the new text says own drawings, third-party logos remain trademarks, calendar shape shares geometry; no license is claimed for the icons; the "Bigme-derived data" phrase for the shim and the squircle-mask sentence were also changed); (3) the second accessibility-service package was NOT found in `backups/device-snapshot-20261205-eve/` (nor in any settings-secure backup), so it was not in the redaction list that night (resolved on the morning of 12-06: the owner named it, it is now in pii_scan and stage_public); (4) go/no-go for publishing.
- **Public clone:** local branch `prep-v1.1-20261206` from main abc8336, one commit, NOT pushed (the old parked branch `prep-v1.1-20261205` untouched). Publish order and rollback: `docs/PUBLISH-v1.1.md`.

## 2026-12-05 evening — InKognito v1.1 PREPARED, NOT PUBLISHED (owner: wait for the LUT-from-files work)
- **State:** `work/rom/payload.json` = v1.1-20261205 with E-Ink Control 0.16.0 (42dc3b9a), Lock & Sleep 0.3.3, einkui 0.4.11,
  eink-compat 0.1.59. Pack built and verified (35/35 payload files identical inside system.img, dev-tests 169 passed) but never
  booted or flashed: `release/InKognito-B1051CPro-v1.1-20261205.zip` (a114c9ba). **This zip is NOT a release: do not upload it.**
  Nothing was pushed; no GitHub release, tag or asset exists for v1.1.
- **Why not published:** release-src (installer `luts` command, INSTALL, credits/LICENSES "color tables not distributed") already
  describes the LUT-from-files stream, but the shipped module 0.1.59 still embeds the tables and reads no files.
- **Owner decisions (5.12):** (1) wait until the LUT-from-files module is finished and tested on the tablet, then release v1.1 with
  everything; (2) release it as a regular release, latest (single zip, Google apps via `install --gapps`, a path never run on a
  tablet: say so in the notes); (3) publish the 42 brand-art PNGs + ART-LICENSE.md (CC BY 4.0) with that release.
- **Public clone:** `~/Desktop/bigme-b1051c-android16` main = origin/main (abc8336). The prepared commit 6ddcfa8 is parked on the
  local branch `prep-v1.1-20261205` (art and LUT-file sources held back, STATUS redacted by hand). Redo staging at release time.
- **Carry over to the real release:** rebuild after the LUT module lands (new module version, new payload sha, new date in the name
  if not 5.12); `work/rom/updates/b1051c-eink-compat.json` already says 0.1.59 with a v1.1 asset URL in the private tree only;
  add the owner's second accessibility-service package to the staging redaction list; attach the HeliBoard source tarball to the
  new release; einkctl 0.15.27 content (IconFrames, icon stream) is inside 0.16.0 and was never reviewed; icons module 0.1.10 is
  not in the payload. Draft notes: `release/RELEASE-NOTES-v1.1-20261205.md`. Owner confirmed the 0.16.0 UI on the panel (5.12).
- **Icon switch (owner approved 5.12, done night 5/6.12):** `payload.json` now points at icons module 0.1.10-rom1 and the pack
  `InKognitoIconPack-rom-20261128-lc.apk` (the one on the tablet, vc 29931630); backup `payload.json.bak-20261205-pre-icons`. Staged and
  strict-scanned in `work/rom/out/payload-icons-20261205`; `out/payload` and the release zip are NOT rebuilt yet, so the zip above still carries
  the old icons. Details and open points (calendar-page geometry, look-alikes, LICENSES wording): `research/ICONS-INKOGNITO.md`.

## 2026-12-05 — E-Ink Control 0.16.0 (vc79): tabbed card UI in the Lock & Sleep style (LIVE on the tablet, NOT in payload.json, NOT published)
- **What:** E-Ink Control redesigned (presentation only; pref keys, `Eink.apply*`, `Profiles`, services and the tiles' behavior are
  unchanged). Six tabs under the header (Light, Refresh, Color, Motion, Apps, System; last tab in the new pref `ui_tab`), two
  columns, selection = cards (`Ui.card`, selected = on-fill + thick outline), switches = chips, actions = pill buttons, no ripple /
  animation / shadow. Per-app profile editor is now its own screen, InKognito Setup and the tile pick dialogs use the same cards.
  Build: `VERSION_NAME=0.16.0 VERSION_CODE=79 work/app/einkctl/build.sh`, APK `work/app/einkctl-0.16.0.apk` (badging 0.16.0 / 79),
  installed with `adb install -r` (no reboot). `work/rom/payload.json` is still on einkctl 0.15.28; nothing published.
- **Files added** (`work/app/einkctl/src/org/b1051c/einkctl/`): `Ui.java` (cards, chips, grids with equal rows and no orphan cell,
  sliders, tabs, test card `SampleView`, `toggleCard`), `TabLight/TabRefresh/TabColor/TabMotion/TabApps/TabSystem.java`,
  `ProfileActivity.java` (registered in the manifest, not exported). `MainActivity` is now the shell (header, tabs, insets, DPI
  countdown), `SetupActivity` and `Tiles.choose` use `Ui`.
- **Polish round (same day):** odd last cell spans the full row (3 columns: 3 + 2); chips and pills on one line with auto-size
  (16 sp down to 10-12 sp); equal row heights per grid; shorter subtitles ("Some ghosting", "Black and white", "Follows theme" ...),
  "A2 (black/white)" / "Same as the app" / "Same as typing" split into title + subtitle; test card brand bars = teal, gold, steel,
  bordeaux from the palette; Refresh slider "Every N updates while dark"; Light preset cards taller.
- **Owner requests folded in:** (1) System tab: the "Boot the other system" button and its dialog are gone and the status note is
  only the "Running: ..." line (no DSU on this tablet); `Eink.bootOtherSystem`, `runningDsu`, `dsuStatus` and `TileRom` untouched; Tools
  pills are a 2x2 grid. (2) "Accept e-ink broadcasts" chip is now a full-width toggle card "Refresh requests from apps" /
  "Tasker and e-ink apps can refresh the screen" (same pref `compat_broadcasts`, default true). (3) DPI default is no longer the stale
  300: `Eink.dpiDefault()` reads `DisplayMetrics.DENSITY_DEVICE_STABLE` (350 on this tablet; fallback 300). The label says
  "(default 350)", the button "Reset to 350 dpi"; `setDpi` runs `wm density reset` only for the device default, so 300 is a normal value.
  **The reset path is code only, NOT exercised** (the owner's 408 must stay); only the label and button text were seen on screen.
- **Verified on the tablet (408 dpi, adb):** all 6 tabs + profile + Setup + tile dialog in light and dark (`work/design/einkctl016/`,
  status bar cropped); Profile editor: Refresh mode / Colors preset / Full refresh every N lists show all options, a pick writes the
  `profile:<pkg>` JSON (`{"refresh":178,"preset":"Magazine","n":5}`), Reset removes the key; Refresh mode tile dialog opens
  (`cmd statusbar click-tile` with the shade expanded); Export writes `Android/data/org.b1051c.einkctl/files/einkctl-settings.json`,
  Import of that file leaves the prefs identical; Dark theme via `cmd uimode night yes` (ThemeSync: flag dark, wallpaper and keyboard
  theme 4) and back to light with wallpaper md5 and keyboard theme 3 identical to before. Prefs diff vs
  `backups/einkctl-prefs-pre-0.16.0.xml`: only `ui_tab` and ThemeSync's `state_wp_id` (38 -> 46, bookkeeping of the wallpaper swap).
- **Not verified:** the owner's eye on the panel (e-ink refresh behavior of the new layout), Setup page buttons (Apply / Keep
  everything not pressed), the DPI reset path, fresh install without old prefs, DPI other than 408, Dark theme through the QS tile
  itself (the same uiMode switch was set with `cmd uimode`). Slip: one tap of Export landed on the open tile dialog and set the
  refresh mode to Extreme for a few minutes; it was set back to Regal through the tile and the prefs equal the start values.
- **Round 3 (same day, owner requests, presentation only; same 0.16.0 / vc79 APK overwritten):**
  - *Tile dialogs* (`Tiles.choose(..., subs, ...)`): the same one-line subtitles as in the app, one source in `Eink.java`
    (`MODE_TITLES/MODE_SUBS`, `lightSub`, `presetSub`/`valuesSub`, `SAT_TITLES/SAT_SUBS`, `TEXT_TITLES/TEXT_SUBS`) used by the tab
    cards, the profile editor and the tiles. Refresh: Auto "Chosen per content", HD 256 "Best quality", Fast "Some ghosting",
    Extreme "More ghosting", Regal "GU16", A2 "Black and white", Pen "Ink layer". Light: "cold X · warm Y" (real values), Custom
    "Your own mix". Color: "vivid V · contrast C" from `Eink.PRESETS` (stock sys.maga_* / sys.comic_* / sys.video_*), Custom "Your
    sliders". Color boost: Off/Low/Normal/High with "0 % / 30 % / 60 % / 100 %". Darker text: Off/Darker/Darkest with "Level 0 / 20 / 40".
    Back and a tap outside close the dialog (checked on the device with a real tap on the tile and with `cmd statusbar click-tile`);
    no code fix was needed (the dialog is a focusable QS_DIALOG window). The earlier "Back does nothing" was a Back sent in the 1-3 s
    before SystemUI attaches the dialog window; `setCancelable/setCanceledOnTouchOutside(true)` are now explicit.
  - *Uniform text size per group* (`Ui.Card.unify`, run by `EqualRows` = every grid and the tab row): all card titles in a group use
    the largest size at which every title fits on one line (never below 13 sp), subtitles likewise (13 down to 10); pills (`pillButton`)
    in a grid share one size too. Shortened where 13 sp was not enough: Motion "Scroll refresh" Redraw / Full / Off with subtitles "No
    flash" / "With flash" (scroll_clean 1 = GC16 flash) / "Vendor only" (0); System "Wallpaper follows" / "Keyboard follows" are chips
    "Wallpaper" / "Keyboard" under "Follow Dark theme"; Tools pill "InKognito Setup" is "Setup"; Light: On / Follow brightness are two
    full-width chips.
  - *Color tab*: left = test card, Darker text, Bold text + Save preset, note; right = Color preset cards (2 columns, with values),
    Vivid, Contrast, Brightness, Color boost. Fits without scrolling at 408 dpi with 6 cards; with 8 or more it scrolls (page ScrollView).
  - *Saved color presets in the Color tab* (`TabColor`): user presets (`presets` pref, unchanged format) appear as cards after Custom
    with "vivid V · contrast C" (hidden if it does not fit on one line). Tapping one loads it into the global Custom slot: writes
    `vivid/contrast/cbright/ok_sat/level_black`, `selectProfile(4)`, `Profiles.apply`, and moves all five sliders. The highlight is the
    UI-only string pref `ui_color_preset` (cleared by any slider move or a built-in preset; ignored if the stored values no longer
    match). Built-ins show their values and the global Color boost / Darker text; moving any of the five sliders switches to Custom
    (for Color boost / Darker text this also writes vivid/contrast/cbright from the shown values and selects Custom, so a built-in's
    color table such as Comic's is dropped, as with the other sliders). Save preset: dialog unchanged, afterwards the card appears
    highlighted, toast `Saved "<name>"`. `ui_color_preset` is exported and imported like any string pref (importAll accepts unknown
    string keys; a stale name is ignored by the validity check). Profiles has no remove function for user presets: none added, deleting
    is not possible in the app yet.
  - *Apps tab*: columns = clamp(floor(screen width dp / 165), 3, 5) (4 at 408 dpi, 5 at 350), gap 8 dp, titles up to 2 lines at 15 sp,
    summary up to 2 lines with ellipsis, last row not stretched.
  - *Profile editor*: Color boost and Darker text now use title + subtitle like the tile dialog (Normal / 60 %, Darker / Level 20); the
    5-option field is laid out in 3 columns so the page still fits without scrolling at 408 dpi.
  - *Verified*: all 6 tabs, profile, Setup in light; tile dialogs Refresh mode / Light preset / Color / Color boost in light, Back closes
    each (focus returns to E-Ink Control); dark: Color, Apps, System, Motion tabs and the Refresh mode dialog; KOReader user preset
    loaded (sliders and prefs match), built-in tap, slider move -> Custom, test preset saved and visible, then removed again.
    Prefs equal the pre-0.16.0 backup except `ui_tab` and `state_wp_id`. **Not seen on screen:** the Darker text tile dialog (the tile is
    not in the shade; same code as Color boost), dark profile / Setup pages after round 3.
  - *Slips (restored):* stray taps on the Color tab (layout shifted by the accessibility banner after an install) moved sliders; and a
    `force-stop` of the app made Android drop the E-Ink Control accessibility service from `enabled_accessibility_services`; it was set
    back to `<owner-a11y-app>:org.b1051c.einkctl/org.b1051c.einkctl.AppProfileService`
    (the order of the entries before the slip is unknown). Do not force-stop the app on this tablet.
- **Round 4 (same day):**
  - *Color boost / Darker text regression fixed:* they only write `ok_sat` / `level_black` and apply (as in 0.15.28); a selected built-in
    preset or Custom stays. Only a highlighted saved preset gives way to Custom (`ui_color_preset` cleared, profile already 4).
    Tab note: "Moving Vivid, Contrast or Brightness switches to Custom." Checked: Comic stays Comic after moving Color boost.
  - *Odd pref values / highlight (reproduced, fixed):* `Ui.Slider` saves a non-touch change (keyboard / TalkBack) 400 ms later; that
    pending save could run AFTER a preset card was tapped and call the Custom handler, so the loaded saved preset lost its highlight
    (sliders and prefs showed the preset, highlight went to Custom). Reproduced with DPAD_RIGHT on a focused slider followed within
    400 ms by a card tap (log: `loadUser` then `toCustom`). Fix: `Slider.setValue()` cancels the pending save; `showValues` uses it
    for all five sliders. Re-run: no `toCustom` after `loadUser`, highlight kept. Touch drags save on release (no pending save), so the
    odd values seen in round 3 were most likely the owner's own input on the tablet at the same time.
  - *Preset subtitles:* from `Eink.PRESETS` only: non-zero sliders, else the suggested refresh mode, else "No enhancement": Default
    "No enhancement", Magazine "vivid 70", Comic "vivid 90 · contrast 90", Video "Extreme refresh", Custom "Your sliders". Same
    strings in the Color tile dialog.
  - *Delete preset* (Color tab, left column, own row, same size as the pills): `Profiles.removeUserPreset(name)` rewrites `presets`
    without the entry and removes only the `preset` field from every `profile:*` that names it (key removed if it was the only field),
    then `Profiles.apply`; `Profiles.presetUsers` counts them for the dialog. Enabled only while a saved preset is highlighted
    (disabled look otherwise). Confirm dialog: `Delete "<name>"?`, "Apps that use it: N. They go back to the global colors." (N = 0:
    "Apps that use it: 0."), Delete / Cancel; afterwards `ui_color_preset` cleared, profile 4 and values kept (Custom highlighted),
    grid rebuilt, toast `Deleted "<name>"`. Verified with "zz-test" assigned to Chrome (dialog said 1; Chrome's `profile:` key gone,
    `presets` back to KOReader only, other profiles untouched). The owner's "KOReader" was not touched. `presets` is rewritten by
    org.json (no spaces), so its text differs from older hand-written JSON; the content is the same.
  - *State notes:* prefs were restored to the owner's values found at the start of round 3 (profile 4, vivid 90, contrast 90,
    cbright 0, level_black 0 present, ok_sat absent, `presets` text original) with the app's own Import (no force-stop); round 3's
    "restore to the pre-0.16.0 backup" had overwritten those (owner may have changed them on purpose). `enabled_accessibility_services`
    now `<owner-a11y-app>:org.b1051c.einkctl/org.b1051c.einkctl.AppProfileService`, equal to
    the value read earlier in round 1-2 (same order).
- **Round 5 (verification only, 05.12):** one fix: the Refresh mode tile dialog with the "keeps its own mode" note cut the Pen card; the cards and the note title are now compact (Tiles.java grid 2,8,56, card padding 5 dp, note title padding) and the card list scrolls, so Pen shows in full after a swipe (shot tile-dialog-note-light-scrolled.png). Same 0.16.0 / vc79, APK rebuilt and reinstalled.
  - Verified on the tablet: deleted preset gone from the Colors preset list, Color tile dialog and Export, Import restores prefs (A); pick path closes the dialog without a change in Refresh / Light preset / Color (B); Dark theme through the real QS tile recreates without crash and returns to light (C); DPI Reset: "Go back" gives Override 408 and "DPI: 408 (default 350)", Keep gives no override and "DPI: 350 (default)"; at 350 all six tabs, profile and setup fit without scrolling and Apps shows 5 columns (shots *-350-light.png); 300 is a real value (DPI_MIN 100, DPI_MAX 500, steps of 10; only the default value means "wm density reset"); 408 restored (D); SetupActivity read: Keep everything removes nothing, writes setup-choices.json (action keep) and the "setup" prefs (setup_done, setup_time), pressed once with both files backed up and restored byte for byte (E); keyboard slider: DPAD saves after 400 ms and applies to the light hardware, step is max/20 = 11 on the 0..222 slider, so a right/left pair does not return to the same value (F).
  - Not verified: Darker text and Color boost tiles are not in sysui_qs_tiles (click-tile opened Color boost; TileText did not open); clean install and the look on the panel (G).
  - Final state equals the starting snapshot except state_wp_id and ui_tab.
- **Known:** the Color tab with many saved presets scrolls (ScrollView fallback); headings in the dark palette are bordeaux-lift on black.

## 2026-12-05 — Lock & Sleep 0.3.3 (vc14), einkui 0.4.11 (vc36), E-Ink Control 0.15.28 (vc78), eink-compat 0.1.59 (vc60)
- **State at the end of the day:** all four are LIVE on the owner's tablet and listed in `work/rom/payload.json`; nothing is
  published (no GitHub push, no release, `rom/updates` untouched, no ROM pack built). **Next (owner):** more updates in a new
  session first, then ONE rebuild of the ROM pack and the GitHub upload, each with the owner's specific OK.
  Waiting for the owner's eye on the panel: FEATURE-TESTS 41-45 (glow strength already approved on screenshots).
- **Installed on the tablet (adb install -r, no reboot; SystemUI reloaded the plugin: `EinkUI: build 36 attached (0.4.11)`):**
  `work/app/sleep-0.3.1.apk` (0.3.0 first), `work/app/einkui-0.4.11.apk`, `work/app/einkctl-0.15.28.apk`.
- **0.3.1 (vc12), three fixes, installed with adb install -r:**
  - *Live lock wallpaper was cropped even with Fit.* Cause: SystemUI's ImageWallpaper shows a static wallpaper zoomed by
    the framework dimen `config_wallpaperMaxScale` = 1.1 about the center (measured 1.100, offset 0; the stored crop hint
    was already the whole 1860x2480 bitmap, so it is not a crop hint problem; `config_alwaysScaleWallpaper` false). An app
    cannot turn it off, so `Renderer.setLockWallpaper` now draws the page inset by 1/zoom (zoom read from the resource,
    fallback 1.1) on the page color. Measured live lock vs sleep preview: Fit cover edges x 55..1804 vs 56..1803, best
    alignment offset 0,0 px in both Fit and Fill; the plugin clock block did not move.
  - *Main page layout:* left column 45% = larger preview + Show chips + Notifications (+ hint); right = Lock picture,
    Picture, context line + buttons, Fill. In Android style the Show/Notifications block moves to the right column.
    Folder buttons no longer clip ("Choose folder..." single line).
  - *Always the small lock clock in InKognito style:* Android's `lockscreen_use_double_line_clock` is set to 0 when the style
    is InKognito (startup, style card, every render) and the previous value (state_dl_prev, "-" = was unset) is restored
    / deleted when the style switches to Android's lock screen. Verified: with notifications hidden the large "12" clock
    appeared before; with the key at 0 the small clock sits at the sleep text anchor. Not in Backup, no UI.
- **Unified "Lock picture":** one choice for the lock screen and the sleep frame. InKognito = your picture + date/time
  (same block at 332,53 on the page), Android's lock screen = wallpaper + date + battery. The scrim option is gone
  (old exports with `b1051c_lock_scrim` / mode "off" still import: off becomes lock style 0 + mode picture).
- **Lock wallpaper = the same picture as the sleep frame** (no gray scrim). It changes once per sleep cycle (pending at
  the SLEEP relay, applied at wake). ThemeSync (einkctl) now sets only the home wallpaper in InKognito style.
- **UI:** card UI, live preview, More page (shutdown, Wi-Fi, power off, background apps, settings file), centered chips,
  new "Notifications" Show/Hide row (Android's `lock_screen_show_notifications`, also in export/import).
- **Outlined small text + glow:** 64 px clock and 34 px date line, 6 px stroke in the page color plus a soft halo
  (18 px stroke, blur 14 px, drawn twice, page color) behind texts over a picture; the sleep frame and the live
  lock screen use the same numbers. The live date line uses the sleep Renderer's 8 px gap.
- **Stage 3 done (same day, live on the tablet, not published): eink-compat 0.1.59 (vc60) + Lock & Sleep 0.3.2 (vc13).**
  The time of sleep is drawn by the shim with the same glow + outline + fill as line 2 (clock.bin "B1SLPCK2": halo + fill plane
  per glyph; CK1 still read); no plate with module >= 60 (49..59 keep CK1 + plate). Zip `work/module/b1051c-eink-compat-v0.1.59.zip`
  (md5 88f1ae96...), shim source `backups/hwcshim-0.1.59-clock2.cpp` (+ same patch in work/shim/hwcshim.cpp, LUT code untouched).
  Checked: pixel-identical replica, parser fuzz (ASAN), 4 real sleep cycles with `drawn (CK2)`, 12h/24h/dark, negative files.
  NOT checked: the panel itself (owner's eye). Docs: research/phase-d/color/pipeline-v2/MODULE-0.1.59.md, research/phase-c/DEVICE-LOG-20261205-clock2.md.
  Slip: screen_off_timeout was set to 600000 without reading the old value.
- **Lock & Sleep 0.3.3 (vc14):** Screen timeout card on the More page (Settings.System screen_off_timeout; 30 s to 30 min; written directly or via root; in the settings file as "system"). Installed with adb install -r; `work/app/sleep-0.3.3.apk`.
- **payload.json updated (same day):** eink-compat 0.1.57 -> 0.1.59 (so B6 contrast of 0.1.58 comes along), einkctl 0.15.26 -> 0.15.28
  (skips 0.15.27 from another session; 0.15.28 was built from the current source, its 0.15.27 content was not reviewed),
  einkui 0.4.10 -> 0.4.11, sleep 0.2.6 -> 0.3.3; old hashes were checked against the old files before the swap.
- **Not verified:** settings export/import of the new keys on the device (notifications via debug import only, screen timeout not at all),
  Screen timeout with a non-listed value, More page in the Dark theme, folder mode with real pictures in 0.3.1+, a clean install.
- **Known:** Hebrew dates fall back to a system font (Lilita One has no Hebrew); the More grid has 5 cards (one empty cell);
  the screen sleeps ~10-15 s after an adb wake on the keyguard (Android's keyguard timer, not investigated).

## 2026-11-28 — InKognito 1.0 (first stable release)
- **Released:** `InKognito-B1051CPro-v1.0-20261128` (GitHub release v1.0-20261128, not a pre-release; owner approved:
  no beta, first version on the regular line). Beta 1 and its module assets stay where they are (the updateJson
  points at them). The unreleased local beta 2 build was not released.
- **Contents vs beta 1:** eink-compat 0.1.57 (color pipeline v2; text enhancement, optional and off by default,
  `vendor.debug.hwc.shim.text 50` enables it, ~40 ms per full-page refresh in HD 256 / Regal), E-Ink Control 0.15.26
  (Scroll refresh tile, scroll_clean 2), faster color table builds, INSTALL unlock-step fixes. Other components
  unchanged (einkui 0.4.10, sleep 0.2.6, launcher3 0.2.7, heliboard 0.2.1, icons 0.1.9-rom1).
- **Clean install NOT re-tested:** a fresh install from zero (data wipe) of this exact build has not been re-tested;
  the full install path was last tested on 2026-11-11 (alpha 7). Updates from beta 1 and the owner's daily use over
  several weeks are the basis (stated in README, INSTALL, KNOWN-ISSUES, CHANGELOG and the release notes).
- Tooling: build-rom.py accepts stable names `v<major>.<minor>-<YYYYMMDD>` (build number "InKognito 1.0"); tests 115/115.

## 2026-11-12 — ROM beta 1 live on the tablet (update) and released as a GitHub pre-release
- **Live:** `InKognito-B1051CPro-beta1-20261112` (update from alpha 7, only system_b written). Modules eink-compat
  0.1.55, launcher3 0.2.7, heliboard 0.2.1 (all three with updateJson), icons 0.1.9-rom1, gapps suw3; E-Ink Control
  0.15.24. Verified after the boot: 7 modules / 0 failed, 8 apps updated without a Play Protect dialog, Phone and
  Messaging hidden, new keyboard and Calendar icons, status in `persist.debug.inkognito.status`, 0 debugfs denials.
- **Built:** `release/InKognito-B1051CPro-beta1-20261112/` (gapps zip 4306e95b, nogapps cb046d06; system.img 79350e55 /
  7b5e6888; unit + cli + sim 115/115). Drafts: `release/DIST-InKognito-B1051CPro-beta1-20261112/`.
- **Icon pack / icons module:** the ones shipped in alpha 2..7 were built from the developer's tablet. beta 1 ships a
  ROM pack (`build-iconpack.py --rom`) and a ROM variant of the icons module; `build-rom.py payload` refuses a payload
  the private scanner flags. The public alpha 6 release was deleted on 2026-11-12 (owner).
- **Released:** beta 1 as a GitHub pre-release (tag `beta1-20261112`; owner's decision, without waiting for the second
  clean install: a fresh install of beta 1 has not been run on a tablet). Assets: the two zips + .sha256, the three
  module zips the update links point to, the HeliBoard 4.2 source archive. XDA text ready, posted by the owner.
- **Open:** docs/BETA1-FINDINGS.md (second clean install, owner tests, publishing beta 1; cold light maximum and
  Gboard handwriting deferred by the owner).

## 2026-11-11 evening — ROM alpha 7 built (not flashed, not published)
- **Built:** `release/InKognito-B1051CPro-alpha7-20261111/` (+ `-gapps.zip` 4f13a2bd, `-nogapps.zip` 8bb96a46; system.img
  4dcb017e, nogapps 8d500953). Tests on the assembled release: unit + cli + sim 115/115. PII scan clean (third-party
  noise only). Distribution drafts: `release/DIST-InKognito-B1051CPro-alpha7-20261111/` (PUBLISH-CHECKLIST.md).
- **What is in it** (docs/ALPHA7-PLAN.md, status table at its top): stage 1 creates Magisk's preinit store, stage 2
  checks module sepolicy rules against the running policy and loads missing ones live; logcat tag `InKognito`; screen
  timeout / contrast Medium / qs_auto_tiles fixes; model `InKognito B1051C Pro` + build number; Recents "Clear all"
  (launcher3 0.2.6); HeliBoard 4.2 keyboard (module b1051c-heliboard 0.2.0 + RRO, prefs + Hebrew dictionary staged by
  stage 2, Google's swipe library in gapps suw3); keyboard refresh (eink-compat 0.1.54, E-Ink Control 0.15.24);
  installer progress meter + closing message.
- **Live on the tablet (still alpha 6 system image):** eink-compat 0.1.54, E-Ink Control 0.15.24, launcher3 **0.2.6**,
  b1051c-heliboard 0.1.1 (test build with the Google library), einkui 0.4.10, Lock & Sleep 0.2.6.
  Layer backup before the update: `backups/layer-20261111-161651`.
- **Next (owner):** approve the `update` to alpha 7 on the tablet (writes system_b only), then check provision.log,
  the device name, Clear all, the keyboard, 0 shim denials. Then the second clean install (proves the sepolicy fix),
  XDA screenshots from it, and only then publishing (each step with the owner's own approval).

## 2026-11-09 evening — Phase E decisions, ROM alpha 4 + alpha 5, taskbar crash fix
- **Live now:** eink-compat 0.1.49, E-Ink Control 0.15.22, Lock & Sleep 0.2.6, einkui **0.4.10** (QS tile tap fix,
  afternoon), launcher3 **0.2.5** (rebooted ~20:51). Tablet asleep, Lawnchair in front.
- **Taskbar long-press crash (since 18.10) fixed:** launcher3 0.2.5 = `work/launcher3patch/build.sh` hook c): the shared,
  never-init()ed `TaskbarUIController.DEFAULT` is replaced by a fresh, init()ed controller per taskbar. Verified on the
  tablet: popup with Split screen, drag into split screen, no FATAL. Owner test: FEATURE-TESTS 37.
- **Phase E decisions closed (owner approved all recommendations):** list in ROADMAP "החלטות שלב E". Publishing only
  at the very end of the process (no "untested" release). DSU (31) deferred to the very end.
- **ROM:** alpha 4 (= live tablet) and then **alpha 5** built: `release/InKognito-B1051CPro-alpha5-20261109/` (zip
  ee6e82e0, system.img c2f9c97e, nogapps 9a92c07d) = alpha 4 + gapps suw2 (no GooglePartnerSetup) + launcher3 0.2.5 +
  stage 2 hides the Switch system tile. dev-tests 43/43, sim 23/23, pii_scan third-party noise only. NOT flashed,
  NOT published. Building needs no tablet.
- **10.11:** fresh backups; alpha 5 test-flashed as `update` (boot_b + system_b), the stage-2 log-redirect bug found
  and fixed; **alpha 6** built (zip 104bfa16) and flashed as update (system_b only), verified, LIVE. **Soak started
  10.11 on alpha 6, shorter than two weeks (owner: alpha 5 ran almost without complaints); the owner ends it.**
  Distribution package prepared locally (nothing published). Rollback: `backups/device-20261110-204759`.
- **(superseded 10.11) Next (owner's call, "not yet" on 09.11):** fresh device backup + `inkognito.py --dry-run --backup` (does the
  installer pick update = keep data, or install = wipe, on this GSI+Magisk tablet?); declare the soak (≥2 weeks,
  FEATURE-TESTS round); then the test flash with per-write approval.

## Night 2026-10-29/30 — wave 5 (sleep and power), owner asleep, pre-approved ("all writes and reads"; no partition writes)
- **Live now:** eink-compat **0.1.49** (vc50, rebooted 00:58), E-Ink Control **0.15.22** (72), Lock & Sleep **0.2.6** (vc10),
  einkui **0.4.9** (34), KOReader patch `2-inkognito-cover.lua`. ROM payload.json points at all of them (sha prefixes
  verified, pii_scan clean); no ROM rebuilt.
- **Time of sleep on the sleep picture:** Android's SCREEN_OFF arrives 650 ms after setPowerMode(OFF) (measured), so the
  app leaves a box after "asleep since" and writes `clock.bin` (its font's digit glyphs + UTC offset / next DST change)
  next to the frame; the shim writes the local time into the box at OFF (0.5 ms; knob `standby_clock`).
- **KOReader cover mode:** the patch exports the open book's cover (3 s after open) and sends COVER with its identity;
  Lock & Sleep accepts it only from KOReader, copies it as root, pre-renders. Text over a picture sits on a page-colour plate.
- **Power while asleep:** Wi-Fi off after 15 min asleep (default; back at wake / boot), power-off after N hours (default
  never; quiet wake via `b1051c_quiet_wake` so E-Ink Control keeps the light off and draws the shutdown picture).
  E-Ink Control relays SLEEP (screen off) now.
- **Also:** battery level on the lock screen's date line (einkui, switch in Lock & Sleep), apps kept out of the
  background (feature 19, Android's Restricted level, list starts empty), Lock & Sleep settings export / import.
- **Closed:** auto-brightness (16.3, no light sensor on this unit), midnight repaint (a sleeping panel takes no updates;
  date and time read as "asleep since").
- **Wave 6 started:** stock / a9 e-ink broadcasts (E-Ink Control 0.15.22, FEATURE-TESTS 36); the API emulation was
  researched and dropped (owner, 2026-10-30; research/phase-d/API-EMULATION-2026-10-30.md).
- **Owner tests:** FEATURE-TESTS 29–36. Details: research/phase-c/settings-changes.log (2026-10-29 22:5x onwards).
- **Fixed on the way:** I reused version 0.15.20 that alpha 3 had already taken and overwrote its APK; restored from
  work/rom/out/payload, my build became 0.15.21. Trap: mksh's 32-bit arithmetic broke shell-computed epoch-ms values.

## 2026-10-22 10:40–14:40 — owner at the device: physical tests, colour A/B, panel calibration, light presets
- **Live now:** eink-compat 0.1.35 + `post-fs-data.sh` with `vivid_fast 1` and `ok_sat 60` (live copy only; module zip
  and ROM payload not rebuilt), einkui **0.4.8** (pill behind the lock screen's "Charged"), E-Ink Control **0.15.14**
  (ok_sat in the profile engine, adb SET_PROFILE / SET_LIGHT_PRESET, light presets Balanced / Warm-leaning / Warm /
  Bed / Custom + QS tile "Light preset"), Lock & Sleep **0.1.2** (Android's folder picker), b1051c-icons **0.1.8**
  (26 overlays; update-icons.py now stages as root and verifies).
- Owner verified: FEATURE-TESTS 16 (regression, after the vivid_fast fix), 17 (colour A/B: ok_sat 60), 18 (lock screen),
  19 (sleep picture, orientation correct). Open: 20 (light presets), 21 (calibration, paused).
- **Colour work resume point:** `research/phase-d/color-calib-2026-10-22/README.md` (results, phone-camera rig,
  commands, traps, the closed-loop plan). Next step waits for the owner's choice of light preset.

## Morning 2026-10-22 06:30–08:00 — Lock & Sleep (feature 18 phase 1; owner's request 06:3x, plan `~/.claude/plans/eink-shimmying-creek.md`)
- **Live now:** eink-compat **0.1.35** (vc36), einkui 0.4.7, E-Ink Control **0.15.11** (61), **Lock & Sleep 0.1.0** (vc1,
  `org.b1051c.sleep`, `work/app/sleep`), launcher3 0.2.4. Front light off in the app. Rebooted twice (07:40 adb,
  08:03 framework `svc power reboot`: the keeper disarmed the frame before the shutdown picture), both clean.
- **Lock & Sleep** owns what the panel shows while locked or asleep: the lock-screen style + scrim (moved out of
  E-Ink Control; same Secure keys, plugin unchanged), the sleep picture (off / one picture: built-in badge or a
  picked file / folder rotation; fit or fill; date + battery overlays; preview; status) and the shutdown picture
  choice (`b1051c_shutdown_screen`, E-Ink Control still draws it). It pre-renders the panel's raw frame (2480x1860
  RGBX, SF's ROT_270 layout) to `/data/vendor/b1051c/sleep/frame.rgbx` as root and bumps
  `vendor.debug.hwc.shim.standby`; the shim loads it (39 ms) and commits it as one GC16 inside `setPowerMode(OFF)`
  before the vendor's OFF. dmesg confirms the kernel finishes that update before `eink_power_down`. While asleep nothing
  reaches the panel (full-refresh helper, pen, vendor commits); one settled GC16 after the wake. E-Ink Control relays
  WAKE / BATTERY / DATE / THEME and disarms the frame at ACTION_SHUTDOWN; the shim also skips while
  `sys.shutdown.requested` is set. Verified over adb (relays, variants, folder, user file, sleep/wake, no crashes).
- **Needs the owner's eyes (FEATURE-TESTS 19):** the picture on the panel at sleep (orientation: the layout matches the
  touch IDC's ORIENTATION_270 mapping and a scrollbar check; `SET rot 90` flips it if wrong), typography, ghosting after
  wake, the ~0.5 s pause before the panel darkens, folder rotation, the settings screen's look. Phase 2 (time of sleep,
  KOReader cover, midnight repaint) is listed in ROADMAP wave 5.
- Provisioning updated: payload.json (einkctl 0.15.11, module 0.1.35, sleep 0.1.1), provision-stage2 (`app_sleep`,
  `app_sleep_start`), backup-layer, stage_public. Trap found: `adb shell su -c "a; b"` runs only `a` as root.
- **09:30, owner's first note: the icon.** Redone in the Bigme language with the frame (`gen.py`): A = Bigme's
  screen-saver drawing (applied: icon pack installed, home screen shows it; icon RRO v0.1.7 staged for the next
  reboot), B = Bigme's lock drawing, C = our padlock + crescent (also the app's own manifest icon, 0.1.1). Owner picks
  in `work/icons-bigme/custom/review.html`.

## Night 2026-10-22 04:00–05:20 — wave 3 autonomous run (owner asleep, approved; report `research/phase-d/color/WAVE3-NIGHT-2026-10-22.md`)
- **Live now:** eink-compat **0.1.34** (vc35; shim: row-incremental colour pass into 3 own cached ION commit buffers,
  persistent pool, fenced client-target pick, B1051C BuildID gate + installer HWC sha check, 3D stages off in fast
  modes, 2 cached table sets, gc16 re-runs the pass), einkui **0.4.3** (lock screen scrim: none by default,
  `b1051c_lock_scrim`), E-Ink Control 0.15.6. Front light left OFF in the app (owner's levels stored; QS tile restores).
- **Review Medium batch C done** (8, 9, 10). Wave 3 step 1 done; step 4 stages live as knobs (all 0 = unchanged);
  §7 lock screen done. 4 reboots tonight (04:20, 04:45, 05:0x, 05:1x), all clean; no crashes, composer stable.
- **Findings:** stock "HD 256" = 177 + the HWC's imageSmoothing (never reached the panel on the GSI; HD 256 = plain
  177 here); Fast dither 3 / 6 = colour restoration off / on; a single own commit buffer serialises panel updates
  in the kernel (hence 3); yesterday's scroll bench swiped the static pane of two-pane Settings (fixed, x=300).
- **Morning:** regression look + A/B of the knobs on the baseline card (protocol in the report §5), then decide the
  defaults and which knobs go per-app / QS. Rollback if anything looks wrong: module 0.1.30 zip + reboot.
- **05:20–05:35, owner's request "the custom lock screen":** einkui **0.4.6** (`LockStyler`): Lilita One clock in the
  display colour mirroring SystemUI's clock (which ignores setTypeface/setTextColor), own date line (the GSI has no
  smartspace), corner shortcut hidden, all per frame and reversible (`b1051c_lock_style`); E-Ink Control **0.15.7**
  adds a "Lock screen" section (style + scrim). Verified by screencap in light and dark; the large-clock mode (no
  notifications) is for the morning (FEATURE-TESTS 18).
- **05:40–06:05, review Medium batches D and F (cheap half):** E-Ink Control **0.15.10** (persistent su shell with
  timeout, window-list foreground, KOReader sender identity, a11y status + button + notification + `A11Y_ENABLE`,
  TalkBack tile states, keyboard/TalkBack slider apply), einkui **0.4.7** (sliders LTR), launcher3 **0.2.4** staged
  (system fingerprint guard), KOReader patch sends with shared identity (self-test marker `.bridge-test`). Also a
  0.1.30 vs 0.1.34 bench A/B (same per-update CPU; 0.1.34 ~12 % fewer Fast updates, ~15 % less composer CPU).
  Open Medium now: "Android default" shade restore, the charger power-key test (owner), and the three einkd/pen
  items (wave 4). Live: eink-compat 0.1.34, einkui 0.4.7, einkctl 0.15.10 (0.15.7–0.15.9 crashed on opening the settings screen: a label added twice, owner report 06:1x), launcher3 0.2.4 (after the next reboot).

## 2026-10-21 afternoon — closing open items before wave 3 (plan ~/.claude/plans/smooth-sparking-raven.md)
- **Live now:** E-Ink Control **0.15.4** (54), module **b1051c-eink-compat 0.1.30** (31; shim `232dc205`), new module
  **b1051c-adbsecure 0.1.0** (USB debugging asks first; the Mac is allowed). Display: global Regal 180, Custom 50/50/50,
  N 15, **Anti-shake off globally** (per app only, owner decision after the benchmark).
- **Anti-shake works:** the e-ink debug nodes are opened as on stock and the composer may write them (0.1.28). Measured
  (`research/phase-d/scroll-bench-2026-10-21.md`): no effect in Regal; Fast/Extreme ~+18 ms per update, smoother look.
- **0.1.29 rejected** (owner: scrolling worse): it let the composer set 3 vendor props. The benchmark later showed no latency
  change (~2x init CPU only); 0.1.30 drops those writes inside the shim, so there are no error lines (was ~140 per 2
  swipes). The "don't sleep mid panel update" idea is parked for wave 5 (ROADMAP).
- **Public staging fixed locally** (nothing pushed): 304 files instead of 15,437, PII scan 0 hits. The public HEAD
  `37f7b23` still contains personal data; the owner reported it, and a fix waits for the owner's word.
- **Kernel Q2 re-checked** (`research/phase-d/pen/KERNEL-PEN-PATH.md`): a key alone may not unlock Regal. Regal also
  needs REGAL data in the LK waveform (unknown), the verify retries on every update, and Regal falls back to GU16 for 3 s
  after pen/A2 updates.
- **Security items:** all reported by the owner (14:19). **Backup:** `backups/layer-20261021-113328`.
- **Owner decisions 21.10 evening (wave 3 opened):** the verification round (`FEATURE-TESTS.md` 1–9) is the owner's,
  at their own pace, and does not block wave 3; per-app Anti-shake is a user setting (no action); **the lock screen
  joins wave 3** (ROADMAP wave 3 §7: 20 % keyguard scrim + the 5 % darker home). The 24 open Medium review findings
  got a recommended order in ROADMAP ("ממצאי ה-Medium"), batches A–F, awaiting the owner's OK. Charger power-key test
  added as verification item 12.
- **Medium batch A done (E-Ink Control 0.15.5 → 0.15.6, no reboot):** SystemUI plugin re-enabled once per boot
  when a SystemUI crash disabled it; Launcher3/Recents counts as home and Settings no longer does; DPI "Keep?"
  countdown survives activity recreation; after Active apps → Stop the accessibility service (found to stay
  *crashed*, never rebound by the system) and the keeper are recovered from the tiles / settings screen / KOReader
  bridge. All but the DPI dialog verified on the tablet. Log: settings-changes.log 15:57 and 16:02.
- **Medium batch B done:** KOReader light patch `1-bigme-eink.lua` (959da9d9) on the tablet: re-reads the QS/E-Ink
  Control light before every action, Toggle works when KOReader starts with the light off, "+" after "off" keeps the
  state in step. Loads clean (12 s launch over adb); interactive check = FEATURE-TESTS item 15.
- **Wave 3 step 0 done (16:20–17:09, owner at the device):** baseline card (`work/design/color-baseline/`) shot in
  6 states (S1 daily Regal+Custom, S2 pipeline off, S3 HD 256, S5 Fast, S6 Fast+colour restore, S7 = S1 with the
  front light on); S4 skipped because on this GSI "HD 256" reaches the kernel as 177 dither 0 (global_dither 0) =
  plain 177. Fast = dither 3, with colour restore dither 6. Folder `research/phase-d/color-baseline-2026-10-21/`
  (screencaps + states.log; the owner's photos go to `photos/`, `sort_photos.py` names them). Tablet back to daily
  state. Next = batch C = wave 3 step 1 (shim: rect-only colour, own CT + fence, BuildID gate).
- **Still open for the owner:** copying the backup + `work/app/debug.keystore` off the Mac.

## 2026-10-21 night + morning — code review + InKognito alpha 1 ROM (plan ~/.claude/plans/smooth-sparking-raven.md)
- **Review of the live code:** method from github.com/FelixGraeber/claude-android-audit-skill (its pipeline ran on a
  staged copy: gates C1/C7/H2/H5/H6, score withheld; its checklists used as lenses) + 9 lenses incl. native, root
  scripts, sepolicy and fresh-device readiness. Every live artifact was hash-matched to its source (no drift).
  122 findings, 102 survived adversarial verification (9 High, all handled; 38 Medium, 55 Low, 0 Critical). Report:
  `docs/REVIEW-2026-10-21.md` (+ appendix `docs/REVIEW-2026-10-21-findings.md`).
- **Fixed and live (verified on the tablet):** E-Ink Control **0.15.3** (53; KOReader bridge only while KOReader is
  in front, root/adb `SET_LIGHT`, LEDs never lit while the screen is off), module **b1051c-eink-compat 0.1.26** (27; shim pen-up watchdog, einkd survives
  vanished input devices + SYN_DROPPED resync, GSI detection by /system/phh, install guard). Reboot 07:54 OK.
- **ROM:** `release/InKognito-B1051CPro-alpha1-20261021/` (system.img `24b2c073…` (+ Anti-shake, module 0.1.28); owner decisions 21.10: density 350 = module 0.1.27, USB debugging asks first = ro.adb.secure=1 in the image; = TD16 GSI + /system/etc/inkognito
  payload + init hook; boot/vbmeta/logo = the live partitions; fastboot scripts for mac/linux/windows; docs).
  Builder `tools/scripts/build-rom.py`, sources `work/rom/`. First boot: stage 1 (zygote-start) installs the Magisk
  modules and reboots (after committing any pending userdata checkpoint), stage 2 installs/configures the apps during
  Google setup. Zip 1.25 GB `b2026ea1d4505e59…`. **Not flashed anywhere yet; test plan in the review report §6.**
- **Backup 21.10 11:33:** `backups/layer-20261021-113328` (399 MB, SHA256SUMS 18/18). Correction (critic): of the 9 High review findings, 4 are fixed and verified on the tablet; 5 exist only in the ROM provisioning (dry-run only).
- **Incident 00:01:** a read-only `magisk --sqlite 'SELECT sql FROM sqlite_master'` crashed magiskd; fixed by a reboot.

## Night 2026-10-19 02:15–04:00 — design board 05 applied (owner asleep, overnight work approved)
- **Live:** E-Ink SystemUI plugin **0.3.4** build 23 (InKognito palette in the shade, riveted light sliders,
  `b1051c_shade_palette` 1/0), E-Ink Control **0.12.2** build 38 (InKognito look, Rubik + Lilita One in assets,
  setLight never drives the LEDs while the screen is off), Magisk module **b1051c-fonts 0.1.0** (Rubik as
  Roboto-Regular.ttf, needs a reboot; done 03:10). WRITE 7 logo unchanged. No partition writes tonight.
- Canvas: board 06 "Built on the tablet" (screenshots, SSID redacted) next to board 05.
- Front light: switched off at 02:22 so the panel stayed dark in the bedroom; restored to cold 222 / warm 180 at the
  end with the screen off (comes back on the next wake) — see settings-changes.log.
- Regression found and fixed: plugin 0.3.3 painted the expanded QS cream (unbounded RenderEffect), 02:33–03:34.
- Night mode restored to auto (it was forced no/yes for screenshots). Lawnchair text colour was already Dark.

## Morning 2026-10-19 00:40–01:30 (plan ~/.claude/plans/iconframes-java-jaunty-rabin.md, approved)
- **Live after a clean reboot (01:19):** `b1051c-eink-compat` **0.1.12** (shim `bb2248ce…`: + stock-style page
  count, `page_min_pct` 40, bounding box of changed 8×8 cells), `b1051c-icons` **0.1.6** (owner-approved custom
  drawings as fallback: KOReader, E-Ink Control, Gallery, Gemini, Home, Docs, Magisk; generator no longer overlays
  service/receiver icons), E-Ink Control **0.11.2** (shutdown/reboot screen, KoBridgeReceiver, own notification
  icon), KOReader patches `koreader/patches/{1-bigme-eink,2-bigme-light-dialog}.lua`, KOReader profile n 0.
- Settings: `stay_on_while_plugged_in` 0 (lock screen sleeps on the charger), locale en-US-u-mu-celsius + 24 h.
- Boot logo: `work/bootlogo/` (cream/white 1860×2480, step-2 frames), `tools/scripts/logo_tool.py` (round trip
  byte-identical; candidates `logo-candidate-{cream,white}.bin`, 9.2 MB of 15 MiB, NOT written). Partition has a
  cert1/cert2 trailer; LK logs `img_auth_required = 0`.
- Design: palette card `work/design/palette-test-1860x2480.png` on the tablet; board 05 "InKognito Badge" on the
  design canvas. Public repo pushed `bb5d7fd` (book list and the staging script itself stay private).
- Global refresh is HD 256 + Magazine since between 00:17 and 01:12 (not set by a logged step; owner to confirm).

## Overnight 2026-10-19 00:00–00:30 (owner-approved; supersedes the versions listed in the next section)
- **Module `b1051c-eink-compat` 0.1.11** (zip `d714838d…`, shim `7597ce3b…`), verified after a reboot (00:20):
  (1) `setLayerSurfaceDamage` with 0 rects (HWC2 "whole buffer") is passed as one full rect: the Bigme HWC read 0
  rects as "no change" and skipped every frame of CPU-drawn apps (KOReader; = vbbot issue #6). (2) Settled full
  refresh: `vendor.debug.hwc.shim.gc16_req` (and auto-N) -> one GC16 re-send of the final frame after 350 ms quiet,
  also on a static screen; replaces the 1.2 s commit_mode-4 window that flashed every frame of a transition.
- **E-Ink Control 0.10.9 build 32** (refresh/color tiles open an e-ink pick list; clearScreen = gc16_req; US
  spelling), **SystemUI plugin 0.2.6 build 17** (gap under the light sliders, no marquee in tile labels).
- **KOReader** v2026.07.1 (owner-installed) restored from the stock backup with `research/koreader/build_restore.py`:
  ZenOS + settings + history + statistics + 8 sidecars; books on the SD card `/storage/<SD_UUID>/Books`, 70 renamed
  to Hebrew (`research/koreader/rename-plan.json`, undo script next to it). Profile: Regal + preset "KOReader"
  (contrast 30) + N 6. derainbowify.koplugin built from source (`work/koreader/`). Icon pack rebuilt (KOReader A).
- After a reboot adbd is not root: `getprop vendor.xrz.*` from the shell reads empty — use `su -c getprop` or
  `adb root` (build-iconpack.py needs `adb root`).
- Rollbacks: shim `/data/local/tmp/shim-e548e050.so` (+ module zip 0.1.10); KOReader `koreader.fresh-20261019`;
  layer backup `backups/layer-20261019-000113`.

## Current state — 2026-10-18 23:30 (sections below this one are history)
- **Partitions:** slot `_b`; boot_b = `57d07a2b…` (stock Mar-2026 kernel + Magisk 30.7 + microSD 50 MHz DTB cap,
  WRITE 6); vbmeta_b flags=1; system_b = TD16 GSI; misc/seccfg clean (no verity warning, cold boot OK 13:26).
  No partition write pending. Only planned ones: logo (wave 7) and the ROM flash (Phase E), each with approval.
- **Magisk modules:** `b1051c-eink-compat` **0.1.10** (zip `aec1f8de…`: shim `e548e050…` with Bigme colour
  pipeline, force_regal, auto GC16 every N; einkd; SF watchdog + 1008 guard; stock IDC; phh-su stub; framework RRO
  1.1 = squircle icon mask + Wi-Fi-only configs; Wi-Fi-only and no-fingerprint feature files), `b1051c-gapps`
  (MindTheGapps subset, FRP never armed), `b1051c-icons` 0.1.3 (private Bigme icon RROs).
- **Apps / overlays in /data:** E-Ink Control **0.10.5 build 28** (`b3ebcdbd…`; 0.10.6 build 29 built, not yet
  installed: refresh/colour tiles open a pick list instead of cycling); SystemUI plugin `org.b1051c.einkui` 0.2.4
  build 15; Lawnchair 15 Beta 3 = default home + private icon pack `org.b1051c.iconpack`; Launcher3 runtime RRO
  `org.b1051c.overlay.launcher` 1.1 (search bar hidden, nav-row height fix).
- **Fixed this evening (other sessions, see the log):** microSD (WRITE 6 + SD guard in every boot-writing script),
  taskbar long-press crash with Lawnchair as home (stale hotseat item removed; any taskbar-icon long-press still
  crashes Launcher3 — avoid it), com.android.phone ANR loop (module 0.1.9), fingerprint IVirtualHal loop (0.1.10),
  nav-row refresh button on a static home screen (app 0.10.5).
- **Waves:** 0 and 1 done; 2 implemented, waiting for the owner's panel review; next = wave 3 (colour). KOReader
  work deferred to wave 8 until the owner says otherwise.
- **Owner feedback 23:15 (to do):** refresh/colour tiles should open a dialog (done in 0.10.6, to install); the
  lower QS light slider overlaps the tiles (needs a look on the device); question about the nav-button layout
  (end-aligned tablet taskbar) and auto-hide.
- **Backups:** layer backups `backups/layer-20261018-{123754,163435}` (a new one is due before wave 3); dump and
  settings backup copied off-machine by the owner (Google Drive, 2026-10-18 evening); dump folder made read-only.

## Phase C result — 2026-10-18 00:45 (owner-verified on the device)
TrebleDroid Android 16 + Magisk 30.7 + module v0.1.3 on slot B: **full-screen colour picture** (dark), **touch smooth
and correctly oriented, stylus works, Wi-Fi works**, density 300 good, faster with animations off. Boots without the
power-press routine; the module keeps SF unwedged (watchdog) and HW overlays off (SF 1008, so the shim always has a
client target). Not yet checked: frontlight, sleep/wake, BT, audio. Next = Phase D (e-ink feature parity with stock).

## Feature roadmap — 2026-10-18 12:30
Owner answered FEATURES-NEXT (`bigme features.docx`). Waves 0–7, then ≥2 weeks soak, then Phase E (dedicated GSI ROM):
`docs/ROADMAP.md`. Test log: `docs/FEATURE-TESTS.md`. Wave-0 probes 12:33 (read-only): FRP off verified (`ro.frp.pst`
empty, no persistent_data_block); kernel has `hall_key` (event1), `bt_key`, `pt_mt`, Wacom; MTK LIGHT + PROXIMITY sensors
listed, but system_server's light activation logged PERMISSION_DENIED/BAD_VALUE (needs a test in wave 5); load avg ~16
is D-state MTK kthreads (CPU 785% idle), not a problem. Logo partition format: `research/boot-logo/LOGO-FORMAT.md`.
Wave 0 done so far (12:45): layer backup `backups/layer-20261018-123754`; app **0.9.0 build 17** (night schedule removed, Colour
restoration toggle + QS tile, keeper restarts on update and keeps the light off when started asleep); plugin **0.2.4 build 15**
(flame icon). Waiting for the owner: cold boot from full power-off, anti-alias look, hall/touch-off/pen-button getevent, Regal log.

## Phase D state — 2026-10-18 05:00 (superseded by "Current state"; details in research/phase-d/CONCLUSIONS.md §2b/§2c)
- **Installed and verified after a reboot (04:27):** Magisk modules `b1051c-eink-compat` **v0.1.6** (shim with Bigme
  colour pipeline + processImage crash guard, SF-1008 guard loop every 10 s, `einkd` check_commit pulser) and
  `b1051c-gapps` (MindTheGapps 16 subset: Play services, Services Framework, Play Store; GMS self-updated to 26.40.32).
- **Apps (in /data):** E-Ink Control **0.7.2** (refresh modes on `global_refresh_mode`, colour profiles, front light
  synced with QS, tiles Refresh mode / Clear screen / Colour / Greyscale / Front light / Anti-shake / Switch system,
  nav-row refresh button, shade theme settings; WRITE_SECURE_SETTINGS granted) and the **E-Ink SystemUI plugin**
  `org.b1051c.einkui` build 14 (platform-signed OverlayPlugin: e-ink light/dark shade, outlined tiles, cold/warm
  light sliders replacing brightness, notification cards in B/W).
- **Owner-verified:** nav refresh button, vivid. **Pending owner review:** shade theme, sliders, tiles, auto refresh
  every N (einkd), notification styling, Google sign-in (+ uncertified registration, see `work/gapps/README.md`).
- Next features + open questions: `research/phase-d/FEATURES-NEXT.md` (40 items, with recommended answers).

## Phase D progress — 2026-10-18 01:30 (superseded: the global refresh knob is `global_refresh_mode`, not `force_…`)
- **Knobs verified on the device:** frontlight `…/1-0036/lm3630a_{cold,warm}_light` raw **0–255** (wraps above 255;
  Android's brightness drives the dummy `lcd-backlight`, not the frontlight); **`vendor.xrz.force_global_refresh_mode`**
  is read live by the vendor HWC (179 → commits mode 0xb3, -1 → 0xb2); kernel `eink_debug` accepts writes to
  `saturation`, `contrast`, `brightness`, `anti_flicker` (a **level**: `set_anti_flicker_level`), `global_dither`;
  driver **v5.03_20260301**, `panel_type=0x21` (colour panel recognised — why the GSI shows colour).
- **App `org.b1051c.einkctl` "E-Ink Control" v0.3.0** (`work/app/einkctl`, Gradle-free `build.sh`, Magisk su policy
  for uid 10144): frontlight cold/warm sliders + on/off, auto-off while the screen sleeps, optional link to Android's
  brightness slider with a warmth mix; global refresh mode (Auto/Normal/Fast/Regal/HD/GL16/A2); "Clear screen" (two
  full GC16 commits, verified); anti-flicker + saturation/contrast/brightness (ranges pending stock analysis);
  **per-app refresh profiles** via an accessibility service (verified: Settings→179, home→-1); QS tiles Refresh /
  Clear / Light / Switch system; foreground keeper service re-applies everything at boot.
- **Dual system (DSU):** stock system_b + signed AVB hashtree footer (`work/dsu/stock-system-dsu.img`, `d4feb51a…`,
  ext4 region identical to stock) installed with `gsi_tool` (+16 GiB separate userdata), then **disabled**; the app's
  "Switch system" = `gsi_tool enable --single-boot` + reboot; from stock, return = reboot (one-shot) or the DSU
  notification. **Stock DSU boot not yet tested.**
- Screen-off trace: HWC `SetPowerMode(0)` → kernel `eink_suspend` only (no black frame seen in logs); why the panel
  shows black when asleep still needs the owner's eyes.

## Gates passed tonight (read-only)
- **G5 23:14** `adb-check stock`: slot `_b`, boot_completed 1, kernel `#1 SMP PREEMPT Wed Mar 18 20:50:16 CST 2026`,
  `veritymode=eio`, **vbmeta digest `e9211d4a…` = offline prediction**, no DSU, setup complete.
- **G4 23:16** `mtk-check` (preloader caught after `adb reboot`): GPT unchanged; misc slot B; super LP slot-1 = backup;
  vbmeta_b / vbmeta_system_b / vbmeta_vendor_b / boot_b = stock. seccfg vs May: `+0x10` 0→1 (dm-verity state),
  lock_state still 3, AVB entry `avb.managed_verity_mode` = `e9211d4a…`. DA left connected (tablet held in DA).

## Phase C writes + first GSI boot (2026-10-17, all owner-approved, all read back)
- **WRITE 1 23:22** vbmeta_b ← flags=1 copy (readback `12e57602…`). Stock booted (press routine): `veritymode=disabled`,
  digest `5a084f7a…` = prediction, no verity dm devices, /data survived (FBE keys not bound to the digest). **G6 passed.**
- **WRITE 2 23:33–23:39** GSI → system_b extent 0. Pre-image == stock slice `d2e0fe99…` (mapping proven); readback `a0704a79…`.
- **WRITE 3 23:41** metadata + userdata head zeroed, readback all-zero (G7: owner confirmed data disposable, backup uploaded).
- **First GSI boot 23:41:48** (press routine): USB "TrebleDroid vanilla" + ADB at 23:43:32; **`sys.boot_completed=1` at
  uptime 80 s**; slot `_b`, TD16 fingerprint, userdebug, `veritymode=disabled`, SELinux enforcing, /data re-formatted
  FBE, uptime monotonic (no reboots). Kernel = stock Mar-2026 boot_b. Evidence: `research/phase-c/20261017-234432-adb-gsi/`.
- Display: `init.svc.bootanim=running` after boot_completed + Mali fence timeouts in hwcomposer → SurfaceFlinger GPU
  wedge (HiBreak trap; fix = phh SF GL/HWC backpressure off). Composer runs (pid 1495, frames 2480×1860) but is
  denied `vendor.xrz.*` sets (expected; compat module). 4442 `ccci_mdinit` denials = modem noise.
- **Runtime fix 23:45 (owner-approved, /data props only):** `adb root` OK (`u:r:su:s0`);
  `persist.sys.phh.enable_sf_{gl,hwc}_backpressure=false`; `ctl.restart surfaceflinger` (framework restarted with it,
  no kernel reboot). Afterwards: bootanim stopped, **0 Mali fence timeouts**, Launcher3 focused. After a wake key +
  `wm dismiss-keyguard`, `screencap` shows the **correct Android 16 home screen, 1860×2480 portrait**
  (`research/phase-c/20261017-234432-adb-gsi/screencap-awake.png`). Panel (owner): **4 copies, portrait, in the right
  quarter** — the HiBreak 4:1 packing bug the shim fixes.
- **WRITE 5 23:54 (owner-approved):** misc+0x1000 ← 1 (LK OTA-pass word), built from the LIVE misc (Android 16 had set
  bootctrl B tries 7→1 via markBootSuccessful, successful=1 — valid AOSP state, LK logs `retry = 0, 7` ×77 showing it
  does not decrement a successful slot — and added misc_kcmdline/misc_control messages at 0x8080/0x80c0). Only 4 bytes
  differ; readback `7a54f6ab…`; pre-image kept. Before it, seccfg's AVB digest had become `5a084f7a…` (LK rewrites
  seccfg every boot; lock_state 3). GSI booted after the routine (23:55). Clear-result check pending (next DA session).
- **SF wedge recurs on every GSI boot** even with the persist props =false (2/2 boots); one `ctl.restart
  surfaceflinger` after boot clears it (00:00, panel back to 4 copies). Module **v0.1.1** (`7cf6eae7…`): service.sh
  watchdog (one SF restart if bootanim still running 15 s after boot_completed), real META-INF installer
  (v0.1.0 had an empty META-INF), extra composer `system_prop` read rule.
- Magisk candidate ready: `work/phase-c/boot_b.magisk-v30.7.img` (`170538a9…`, kernel+DTB identical to stock).
- **00:03 write-5 result (read-only DA):** seccfg `dmverity_state` 1→**0**, `lock_state` **3**, AVB digest zeroed,
  misc+0x1000 back to 0 (LK cleared it). **WRITE 4 00:04** boot_b ← Magisk image, readback OK (a first attempt was
  refused by mtkclient — relative path — nothing written, boot_b verified still stock; script fixed). **Boots since
  then without the power-press routine** (00:04, 00:07) → hidden warning gone.
- Magisk 30.7 runs (`/debug_ramdisk/magisk -v` = 30.7:MAGISK:R). /data/adb/magisk populated by hand from the same APK
  (no Magisk app UI) → `magisk --install-module` installed module v0.1.1; after reboot the module is mounted, xrz props
  seeded, shim loaded into composer (pid 1264). **Shim rewrites every EINK_UPDATE** (fd → RGBA client target,
  mode 0xb2, full area, ret 0).
- **Problem found:** TrebleDroid's `phh-su --daemon` (`sudaemon`, su.rc) bind-mounts `/dev/su/su` (nosuid) over every
  `magisk` binary incl. `/debug_ramdisk/magisk` → init's `magisk --service` / `--boot-complete` fail
  (`nosuid_transition` denied, exit 127) → module service.sh (SF watchdog) never runs. SF restarted manually 00:12.
  Fix candidate: module stubs `/system/bin/phh-su` (no system write). `phh-securize.sh` NOT used (rewrites system).
- **Owner 00:13: one full, correct picture, in colour** (dark, inaccurate colour), UI tiny, sluggish, touch rotated 90°.
- **UI settings 00:18 (approved):** `wm density 300` (was 213), animation scales 0, screen timeout 10 min
  (`research/phase-c/settings-changes.log`).
- Touch cause: stock `/system/usr/idc/pt_mt.idc` + `Wacom_I2C_Digitizer.idc` (`touch.orientation = ORIENTATION_270`)
  live in Bigme's system image, absent on the GSI; touch raw axes are landscape (2480×1860).
- **Module v0.1.2 (`7a8b91e1…`, installed 00:19 with `/data/adb/magisk/magisk` — `/debug_ramdisk/magisk` was phh-su):**
  stock IDC files, `ro.sf.lcd_density=300`, phh-su stub (label `phhsu_exec`; `phhsu_daemon` is permissive).
  **Reboot 00:20, no presses:** boot_completed 00:21; Magisk `--service`/`--boot-complete` exit 0; sudaemon = `sleep`;
  no phh bind mounts; watchdog logged one SF restart → bootanim stopped; touch + pen at `Rotation270`.

## Current device state before Phase C writes (historical, superseded by the section above)
- Android 14 stock reached **initial setup** (owner-confirmed); `sys.boot_completed` not yet checked over ADB;
  USB debugging off.
- Slot **B** active (misc: suffix `_b`, B prio 15/tries 7/successful, A prio 14/unsuccessful). **Slot A is not a fallback.**
- **boot_b = official stock** (`dd26e524…`, kernel built 2026-03-18), **no Magisk, no root**. boot_a not re-read (last known: Magisk).
- vbmeta_b / vbmeta_system_b / vbmeta_vendor_b = backup (re-read by Codex). super = backup and slot-B hashtrees (earlier full read).
- `/metadata` was zeroed and the userdata head partly zeroed; Android re-created both at first boot → tablet data = fresh setup.
- **Hidden LK dm-verity warning on every boot** (sticky seccfg state, `veritymode=eio`): invisible on e-ink; LK powers
  off after 5 s unless power is pressed. Routine: short presses ~1/s for ~10 s at boot. Not fixed (optional fix: runbook / research note §4).
- Writes done on 2026-10-17 (all approved): misc (several, final = `4dc68cb2…`), metadata (DSU fixes, then zeroed),
  boot_b (several times — stock boot_a image, Magisk again, … — final = official stock boot_b), userdata first 2 MiB
  (an erase meant to be 256 MiB; stopped by the mtkclient `es` bug). Never written: seccfg, lk, preloader, tee,
  vbmeta*, super, calibration partitions.

## Corrections — do not reuse these earlier conclusions
| Earlier claim | Now |
|---|---|
| Phase-A loop = LK e-ink display / PMIC latch; cold power-off cures warm-reset loops | **Refuted** for every stored session: each ends in LK's deliberate warning power-off (`mt_power_off new` ~5.04 s after the verity check), not a hang. Cold power-off "worked" most likely because power was held through LK's 5-s window. |
| `start save pllk log` = LK jumping to the kernel | Wrong — it is also on the power-off path. |
| DSU route closed: the GSI fails early (×2), Magisk ruled out | **Confounded / inconclusive.** Every stored loop session is the warning, but this LK does not store kernel-reaching boots (today's successful 19:41 boot is absent from expdb), so whether the GSI ran in the 31–436 s gaps is unknown. Neither failure nor compatibility is shown. (An earlier version of this table said "most likely never ran" — retracted 23:20.) |
| `veritymode=eio` benign | It is the sticky seccfg state that triggers the hidden warning. vbmeta changes don't clear it. |
| Magisk on both slots; Phase C can reuse the Magisk boot | boot_b is official stock (Mar-2026 kernel); the old Magisk image is from the Oct-2025 kernel and is rejected by `phasec_check.py boot`. |
| "No device partition has been written" | Historical; see writes above. |
| fastbootd + `fastboot -w` for Phase C | Banned: fastbootd booted on slot A and rewrote bootctrl. All writes via mtkclient; data reset = zero writes. |
| mtkclient erase is a wipe | `e/es/ess` invert the write result locally → stop after 2 MiB. Use `w`/`wo` with zero files. |
| `bootonce-bootloader` in misc reaches fastboot | LK does not consume it (Codex). |

## Prepared for Phase C (offline, no device writes)
- `tools/scripts/flash-gsi.sh` (rewritten: `adb-check`, `mtk-check`, `vbmeta`, `system`, `wipe-data`, `boot`, `reset`)
  and `restore-stock.sh` (`system|vbmeta|boot|misc|wipe-data|all|super-full`); assertions in `phasec_check.py`,
  LP layout in `lp_extents.py`. Each write: pre-read assertion → typed phrase → write → exact readback.
- Inputs in `work/phase-c/` (`SHA256SUMS.txt`): `vbmeta_b.hashtree-disabled.bin` (1 byte vs stock),
  stock system_b rollback slice, zero files. Magisk v30.7 in `work/magisk/` (GitHub digest verified).
- Verified offline: GSI = raw ext4 (2,211,401,728 B) fits system_b extent 0 (`super+0x23d00000`, 5.06 GB);
  GSI `skip_mount.cfg` skips /product and /system_ext; GSI sepolicy has mapping 31.0; userdebug, `ro.adb.secure=0`;
  LP slot-1 metadata of the backup `bdb54c65…`; misc VAB merge status NONE.
- Offline sepolicy compile test (GSI + our vendor): **passed** (exit 0, `-c 30`; stock control reproduces the vendor
  precompiled_sepolicy exactly) → `research/sepolicy-offline-compile-2026-10-17.md`. Caveats: needs `skip_mount.cfg`
  to be honoured (stock system_ext would break the compile); 46 vendor types have no 31.0 mapping (incl. Bigme
  `vendor_xrz_prop`, `xrz_debugfs`, `xrz_system_file`) → expect denials, relevant to the compat module's props.

## microSD (2026-10-18) — FIXED by WRITE 6
Owner's 128 GB FAT32 card: detected and read fine, but every write at SDR104/96 MHz ended in a data-CRC storm and
MediaTek's `msdc_set_bad_card_and_remove` (card then ignored until re-insert). Same kernel for every ROM → "no ROM
recognises it". **WRITE 6 21:55 (owner-approved):** boot_b ← `work/sdcard/boot_b_magisk_sd50mhz.bin` (sha
`57d07a2b…`) = the Magisk boot_b with the DTB value `mmc@11240000/max-frequency` 100 → 50 MHz (4 bytes at
boot_b+0x195957c). Pre-read = `170538a9…` as expected, readback = `57d07a2b…`
(`research/phase-c/20261018-215432-sd50-boot/`). Verified after boot: slot _b, veritymode disabled, Magisk 30.7 +
3 modules, `/proc/device-tree/mmc@11240000/max-frequency` = `02faf080`, card mounts by itself at SDR104 48 MHz,
128 MiB + 16 MiB (after a sleep/wake cycle) written and md5-verified, 0 CRC / bad-SD events, ~19 MB/s.
Rollback: `tools/scripts/flash-sd50.sh rollback`. Evidence: `research/sdcard/`.
**boot_b is now `57d07a2b…`**: a future boot image (Magisk re-patch from stock, new kernel) must carry the same
4-byte DTB patch or the card breaks again.

**SD guard (22:00–22:20, owner: "guard it so it survives switching ROMs"):** the cap lives in boot_b, so system-only
switches (another GSI, a TD update) keep it automatically. Every path that writes boot_b now enforces it:
- `phasec_check.py sd-status | sd-patch | boot` — one shared guard; `boot` refuses any image whose DTB is not
  stock + cap. Tested: official + WRITE 4 images refused, capped images pass, `sd-patch` of the WRITE 4 image
  reproduces the live `57d07a2b…` byte for byte, patching is idempotent.
- `restore-stock.sh boot|all` → stock kernel + Magisk 30.7 + cap (`57d07a2b…`); `boot-plain` → stock + cap, no
  Magisk (`work/sdcard/boot_b_stock_sd50mhz.bin`, `bc82b1b6…`); `boot-official` = untouched official image,
  emergency only, with an SD warning line.
- `flash-gsi.sh boot` auto-makes a capped copy of an uncapped Magisk image; live pre-image kept as exact rollback;
  `mtk-check` reports the cap of the live boot_b; `adb-check` asserts `/proc/device-tree/.../max-frequency = 02faf080`.
- `magisk-patch.sh` now patches the capped plain image and checks input and output (ran it: output capped,
  `work/sdcard/boot_b.magisk-v30.7.sd50-repatch.img`). Magisk's own re-patch of the live image (= app update) also
  verified to keep the cap.
- Magisk restore/uninstall: `/data/magisk_backup_566c9a01…/boot.img.gz` = plain stock + cap (root-only, 0600);
  `flash-sd50.sh magisk-backup` recreates it (needed again after any /data wipe).
- Not guardable from here: Bigme OTA / SP Flash Tool full flash (both write an uncapped boot) → `adb-check` catches it.

## Phase C next steps (historical — all done 2026-10-17/18)
1. Owner: finish setup, enable + authorize USB debugging → `flash-gsi.sh adb-check stock` (read-only).
2. `flash-gsi.sh mtk-check` (read-only DA session; needs a reboot into the preloader — announced).
3. WRITE 1 (vbmeta_b) → stock boot check → WRITE 2 (system_b) + WRITE 3 (wipe) → first GSI boot → baseline → WRITE 4 (Magisk boot) → module.
Owner items from then: off-machine copy of the dump + settings backup — **done** (Google Drive); dump folder
read-only — **done** 2026-10-18 23:30 (`chmod -R u+w` to undo); optional `brew install scrcpy`.

## History (earlier today; superseded statements are listed in the table above)
- Phase 1 recon + Phase 0 prep: device identity (plan §1); May dump re-verified; super proven consistent with slot-B
  vbmetas; 23 missing partitions + preloader + then-current Magisk boot added (`BIGME_B1051C_system_dump/`, 64 files,
  `SHA256SUMS-2026-10-17.txt`, `MANIFEST.md`); settings/app-data + KOReader backup (`settings-backup-2026-10-17/`,
  private; media/books not included); GSI staged (TrebleDroid `android_16.0.0_r1 ci-20250617`, bvS userdebug,
  raw `a0704a79…`); stock slot-B images extracted (`work/super/`); HWC shim ported (`work/shim/`); Magisk module
  `work/module/b1051c-eink-compat-v0.1.0.zip` (untested).
- Phase A: bootloader getvar OK (unlocked, slot b); `fastboot reboot fastboot` came up on slot A and rewrote bootctrl
  → loop; misc fixed to slot B via mtkclient; then the (now explained) warning loop; device booted after a long power hold.
- Two DSU attempts (Magisk boot, then stock boot_a image) → loops recovered by metadata edits; now known to be the
  LK warning loop. Later: wipes of metadata/userdata head, official boot_b restored; Codex recovery (misc restored,
  owner reached initial setup with the power-press routine).

## Open risks / unknowns
- GSI on this kernel/vendor is untested here (HiBreak Pro Color twin boots TD16 on the same 4.19 line + Android-12 vendor).
- VNDK: TD16 ships no VNDK APEX; reported harmless on the twin.
- Colour path (`panel_type=-1` on stock) needs the shim log-only capture (plan Phase D.5).
- Magisk vs phh su coexistence on TD16; Magisk overlay timing for the composer.

## 2026-12-06 — Load average 16 and Wi-Fi `ahb_apb_timeout` checked: both closed (read-only measurements)
- Load ~16 = the 15 permanent D-state vendor kernel threads (wdtk-0..7, hang_detect, eink/MTK threads) + 1; PSI cpu ~0 → counting effect of sleeping threads, not CPU work, closed.
- `ahb_apb_timeout` (~150/min from hif_thread): only with Wi-Fi on and screen on, 0 with Wi-Fi off or screen off; download ~116-122 Mbit/s; hif_thread ~1.2 % of one core idle → harmless log noise from the stock Wi-Fi driver, closed, no fix.
- Details and tables: research/phase-d/wifi-load-20261206.md (backup of this file: docs/STATUS.md.bak-20261206-wifi-load).
- **2026-12-06 Wi-Fi driver deep dive (closed):** `ahb_apb_timeout` = unconditional bus debug dump in the stock MT6877 conninfra driver on every power-save wake (dumps == driver-own transitions) plus a ~1/s periodic source; not a fault. Power save off cuts lines 58 % but costs +53 mA (+15 %) screen on → keep power save on, no fix. Details: research/phase-d/wifi-driver/FINDINGS.md.
