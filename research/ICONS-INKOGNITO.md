# InKognito icon set wired into the ROM builds (2026-11-28)

Status (updated 2026-12-06): installed on the owner's tablet since 2026-11-28 (module 0.1.10-rom1 + pack `-lc`, see the end of this file).
**Approved by the owner on 2026-12-05 for v1.1** and switched in `work/rom/payload.json` (module 0.1.10-rom1 643179515719055c, pack
`InKognitoIconPack-rom-20261128-lc.apk` 038dd25035b280a7; backup `payload.json.bak-20261205-pre-icons`). NOT published. No adb was used tonight.
Re-verified on the host on 2026-12-05 night (independent of the checks above): pii_scan strict (owner_app,serial,gsf_id,ssid,home_path,company,
name_word,name_he,sd_uuid,lan_ip,book,gmail) = 0 hits on the module zip, both packs and their unpacked contents; every pack/overlay target is
system, a ROM app, ROM_KNOWN or HeliBoard/Play Store (no finding); overlays signed with the same AOSP testkey (a40da80a) as 0.1.9, packs with the
same `einkctl local build` key (2476d54c) as the installed and the previous ROM pack; staging `build-rom.py payload` with strict guard passed (to
`work/rom/out/payload-icons-20261205`; `out/payload` untouched). Bigme-artwork comparison: 0 file/hash copies, 0 whole-path matches against
`work/icons-bigme/icons`; BUT the calendar page body (two rounded rectangles, same coordinates) equals Bigme's calendar glyph geometry
(com.example.einktest) in every calendar icon, and Photos / Play Store / Settings gear / Lock & Sleep look nearly the same as Bigme's (own paths, same look).
Still UNVERIFIED: clean install of the new set on a ROM image (never booted), owner re-selecting the pack in Lawnchair, the DUMP_ICON gap (no output on
2026-11-28), a Play update renaming an icon resource, LICENSES.md/CREDITS.md still describe the icons as extracted Bigme icons (owner to decide the wording).
Older status line (2026-11-28): built locally, NOT in payload.json, NOT published.

## What changed
- Icon set `work/icons-inkognito-min/` (owner-approved): phone is now option e (soft pill handset, green with black outline).
  `tools/gen_min.py` (dialer = `phone_opt_e`), `tools/review_min.py` notes; svg/xml/png and both contact sheets regenerated
  (only the dialer files differ from the previous set). AOSP Search = cyan-lens magnifier, Kindle = black/blue split with the
  outlined wordmark, Google G colored, Photos/App store as before, 16 frame-only icons on our superellipse (n 3.2).
- `tools/scripts/iconset.py` (new): reads the set's `mapping.json`, `guard()` exits if any input is under `work/icons-bigme`.
- `build-iconpack.py`: icons come from the set (xml; dated calendar days `xml/calendar_day/cal_1..31`); guard; new
  `--rom --no-device` (mapping components only, no adb); app label "InKognito icons"; output
  `work/rom/iconpack/InKognitoIconPack-rom-<date>.apk` (never overwrites).
- `update-icons.py`: dev flow repointed (mapping, dated calendar via `--days`); new `--rom-offline` (builds
  `b1051c-icons-v<next>-rom1.zip` without adb) and `--derive-targets <old rom icon module zip>`. The overlay targets (resource
  names + configs of each app's launcher icon, calendar arrays) are in `work/icons-inkognito-min/overlay-targets.json`, derived
  once from b1051c-icons-v0.1.9-rom1.zip. The Google Calendar overlay now has per-day icons in its dynamic arrays.
- `build_icon_overlays.py`: `emit()` split out of `build()`, `--days`, guard on every input.
- `work/icons-bigme/custom/approved.json`: was invalid JSON (stray fragment on line 2), fixed (backup `approved.json.bak-20261128`);
  no build reads it or `rules.json` any more.
- E-Ink Control `IconFrames.java`: Bigme's 4-cubic squircle replaced by the set's frame (40 cubics, 120 viewport, same
  mask + 4/120 ring logic). Bump 0.15.26 (vc 76) -> 0.15.27 (vc 77).

## Outputs
| file | sha256 |
|---|---|
| work/app/einkctl-0.15.27.apk (vc 77) | 8cc914311fe82aa5ddec269ea3771bb3270a25eeba7476e4776347865c83a0cf |
| work/rom/iconpack/InKognitoIconPack-rom-20261128.apk (org.b1051c.iconpack, 28 entries, 27 drawings) | 89cdf15998ea7baa013787c8ca7d067a698673f1951e61b65c5c2401b477b2a5 |
| work/rom/modules/b1051c-icons-v0.1.10-rom1.zip (versionCode 11, 25 overlays) | 643179515719055c55c44a07e39a7b4fe88abde6da72d0b8b9c3a6cbdc00b9c0 |

Checks: `pii_scan.py --strict owner_app` on the three files = 0 hits. Bigme-extracted drawables: every file under
`work/icons-bigme` (icons/, framed/, custom/; 926 files, 768 pathData strings, 339 PNG pixel hashes) compared with all res
files of the 27 APKs (25 overlays, pack, E-Ink Control) by sha256, by decoded PNG pixels and by pathData strings from the
compiled XML: 0 matches. Frame paths of the old custom drawings (first two paths of each): 0 matches. Mapping: 28 of 28 packages
have an icon (27 in the pack; 25 overlays; Chrome, Files, Drive are pack-only; the webview shell is module-only, PNG).
The 16 frame-only icons reuse our own glyph paths from `custom/` (own code), not Bigme art.

## Not wired / differences from before
- payload.json still points at einkctl 0.15.26, BigmeIconPack-rom-beta1.apk, b1051c-icons-v0.1.9-rom1.zip.
- `app.lawnchair`: the previous pack/module held a device-rendered frame icon for it; the set has no drawing and an offline
  build cannot render frames, so the new pack and module leave it out (Lawnchair keeps its own icon). To restore the framed
  version run `build-iconpack.py --rom` on a tablet with E-Ink Control 0.15.27 (frames then use our superellipse).
- The module's description/name no longer say Bigme or private; the module id stays `b1051c-icons`.
- Overlay targets were derived from the previous module, not re-read from the apps: a Play update that renames an icon
  resource needs a device run of `update-icons.py` (dev flow) and `--derive-targets`.

## Device steps for later (NOT executed)
1. `adb install -r work/app/einkctl-0.15.27.apk` (same signing key). Open E-Ink Control once.
2. Module: remove the dev icons module if present; `adb push` b1051c-icons-v0.1.10-rom1.zip, `su -c magisk --install-module ...`,
   reboot. Then force-stop the launcher and delete its `databases/app_icons.db*`.
3. Icon pack: `adb install -r --no-incremental work/rom/iconpack/InKognitoIconPack-rom-20261128.apk`; in Lawnchair re-select
   the pack (icon pack refresh), check the dated Google Calendar icon.
4. Check: `DUMP_ICON` broadcast for Photos/Gmail/Calendar/Phone (module applied), drawer + Recents show the same icons, phone =
   green pill handset, Kindle split tile, QS/IconFrames: run the RENDER_FRAMES broadcast and look at a framed icon (superellipse
   ring, no Bigme squircle). Optional: `build-iconpack.py --rom` with adb to add the Lawnchair frame entry.
5. For the ROM: only after the owner approves, point payload.json at the three files and rebuild (build-rom.py scans with pii_scan).

## Executed on the tablet (2026-11-28, owner approved)
- Backup (rollback): backups/icons-pre-20261128/ (installed iconpack APK, tar of b1051c-icons 0.1.9-rom1 module dir).
- einkctl 0.15.26 -> 0.15.27 installed; module b1051c-icons 0.1.10-rom1 installed via magisk --install-module, one reboot (booted, no keyguard);
  Lawnchair force-stopped and databases/app_icons.db* deleted. 25 icon overlays registered (17 enabled; 8 missing target, app not installed).
- Pack with the Lawnchair frame: work/rom/iconpack/InKognitoIconPack-rom-20261128-lc.apk, sha256 038dd25035b280a795ce426d8f98fa51bcc4e45cf595267e5c5fb374fe6e54cf
  (29 entries; --rom run on the device through a scratchpad wrapper that reads E-Ink Control's frames dir with su; pii_scan --strict owner_app = 0 hits),
  installed (version 1.29931630). The offline pack ...-20261128.apk is unchanged.
- Note: build-iconpack.py as-is needs adb root/su for the frames dir and cannot write a second same-day name; the wrapper handled both. DUMP_ICON wrote no output this run.
- Pending: owner re-selects the pack in Lawnchair. payload.json untouched.
