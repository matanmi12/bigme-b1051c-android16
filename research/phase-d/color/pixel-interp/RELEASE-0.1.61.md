# Release pieces: Blend (pixel_interp 2, still-only) - eink-compat 0.1.61 + E-Ink Control 0.16.2

Built 2026-12-06 on the host. Nothing installed, pushed or published; `work/rom/payload.json` untouched.

## Artifacts

| Artifact | Path | sha256 |
|---|---|---|
| Shim, stripped (device file) | `work/shim/out/0.1.61/hwcomposer.mtk_common.stripped.so` | `8d58ce2534d43c150857f4a27aef4107856dfe0eaa63dbecabae32749507ce2d` (= stillonly out2, byte-identical) |
| Shim, unstripped (symbols) | `work/shim/out/0.1.61/hwcomposer.mtk_common.so` | `9bbdab357ce09ee88592ce9ffe236c5654cd61842b5d5d7e827c27469affbd8c` (differs from out2's `1da4890a...` only by debug-info paths; stripped files are identical) |
| Module zip | `work/module/b1051c-eink-compat-v0.1.61.zip` (105,613 bytes) | `9f178a324a1a75a426a117a8b66359444c8de2ed76a00f1a0fbe85ffe3eea319`, md5 `d54c95a3d3b7cef718cf6959b04ca34f` |
| E-Ink Control 0.16.2 (vc81) | `work/app/einkctl-0.16.2.apk` | `cfc9dc5b57a75f56d05949274e51a0db8e3123707d9c19e111837c0a4c4afbb3`, md5 `819bd92a1399c3328bcd70c00d3c6708` |
| Rollback module | `work/module/b1051c-eink-compat-v0.1.60.zip` | `f5301fc9aa10161699d48cfc46d6ad5d83f66ce7fcd023311a6d627eae2170dd` (installed shim `11b911a5...01e164b9e`) |
| Rollback APK | `work/app/einkctl-0.16.1.apk` (vc80) | `77c2e0b67bf243b5dd19f9d4756409a6f3d43599d10a7c745fadb26a3ba0fbea` |

Source of record: `work/shim/hwcshim.cpp` = stillonly out2 source (backup of the 0.1.60 source: `backups/hwcshim-0.1.60-pre-stillonly.cpp`, identical to `backups/hwcshim-0.1.60-lutfile.cpp`).

## Changes

- Shim: stillonly build (knob `vendor.debug.hwc.shim.pixel_interp`: 0 off, 2 tetra only in the settled retetra pass; nearest for every interactive commit; off in Pen mode; retetra diagnostics in the log, see IMPLEMENTATION.md "Fix 2026-12-06").
- Module 0.1.61 (vc62): zip = 0.1.60 zip contents + new shim + `post-fs-data.sh` line `sp vendor.debug.hwc.shim.pixel_interp 2` (right after `scroll_clean 2`, same `sp`/resetprop pattern) + module.prop version/versionCode. Only these 3 files differ from the 0.1.60 zip (same 17 entries, same order). Mirrored into `work/module/b1051c-eink-compat/` (before: the source dir matched the 0.1.60 zip except its `.so`, which was an older build, sha `841eb22d...`; now it is the new shim).
- Persistence of the user's choice: the module default is only a boot default. E-Ink Control writes pref `pixel_interp` (only when the user touches the tile or the Color-tab chip) and `Eink.applyAll` (KeeperService, every boot / app start) re-applies `setprop ...pixel_interp 2|0` only if that pref exists. Same pattern as `scroll_clean`. So "Blend off" survives a reboot; an untouched device boots with the module's 2.
- E-Ink Control 0.16.2: new QS tile `TilePixelInterp` (label "Blend", subtitle on/off, ACTIVE/INACTIVE). Tap: toggle pref, `setprop ...pixel_interp 2|0; setprop ...gc16_req <uptime>` in one root call (settled pass shows the change). Color tab: chip "Blend colors when still" (left column, under Bold text / Save preset) with a note. Manifest service + `tile_blend` string + `ic_tile_blend.xml` (own simple glyph). Source backup before the change: `backups/einkctl-0.16.1-src-pre-blend/`.
- Local updateJson (not published): `work/rom/updates/b1051c-eink-compat.json` -> 0.1.61 / 62, `zipUrl` has a placeholder tag `TAG-TBD` (fill in the release tag before pushing); `.md` has a 0.1.61 section. `.bak-20261206-pre-0161` copies kept.
- ROM default QS layout (clean installs): `work/rom/defaults/system/apply-system-defaults.sh` line 58 `QS_TILES_TEMPLATE` now ends `...custom(@E@TileColorRestore),custom(@E@TilePixelInterp)`; `ROM-DEFAULTS.md` row updated. Backups: `backups/apply-system-defaults-pre-blend-20261206.sh`, `backups/ROM-DEFAULTS-pre-blend-20261206.md`. `qs_tiles_ensure` will re-set the layout on an existing ROM update because a custom tile is missing, which is intended.

## Install plan (device; owner's OK for partition-free changes only; no in-place shim swap)

Known trap: swapping the shim and `ctl.restart` of composer + SF leaves the panel unable to do GC16 until reboot. So the shim goes in via the Magisk module and a reboot.

```
adb push work/module/b1051c-eink-compat-v0.1.61.zip /data/local/tmp/
adb shell su -c 'sha256sum /data/local/tmp/b1051c-eink-compat-v0.1.61.zip'     # compare with the table
adb shell su -c 'magisk --install-module /data/local/tmp/b1051c-eink-compat-v0.1.61.zip'
adb install -r work/app/einkctl-0.16.2.apk                                      # same signing key as 0.16.1 (debug.keystore)
adb shell svc power reboot
```
Order: module first (staged for next boot), APK before or after is fine; the reboot applies both. Install the APK before the QS command below (SystemUI drops custom tiles of missing packages).

## QS layout on the live tablet (prepared, do not run before the APK is installed)

Trap (bigme-night-mode): `settings put secure sysui_qs_tiles` is reverted on A16; only `cmd statusbar set-tiles` sticks, and it needs the package installed. Read the current layout first and append, because the tablet's layout may differ from the ROM template:
```
adb shell 'cur=$(settings get secure sysui_qs_tiles); echo "$cur"'
adb shell 'cur=$(settings get secure sysui_qs_tiles); case ",$cur," in *TilePixelInterp*) echo present;; *) cmd statusbar set-tiles "$cur,custom(org.b1051c.einkctl/.TilePixelInterp)";; esac; sleep 3; settings get secure sysui_qs_tiles'
```
(run as shell; if `cmd statusbar` needs root, wrap in `su -c`). If the readback lacks the tile, retry up to 3 times (the ROM script does the same). ROM-template form for a layout reset: `cmd statusbar set-tiles 'internet,bt,rotation,custom(org.b1051c.einkctl/.TileRefresh),custom(org.b1051c.einkctl/.TileColour),custom(org.b1051c.einkctl/.TileCover),custom(org.b1051c.einkctl/.TileGrey),inversion,dark,night,dnd,airplane,custom(org.b1051c.einkctl/.TileAntiShake),custom(org.b1051c.einkctl/.TileColorRestore),custom(org.b1051c.einkctl/.TilePixelInterp)'`.

## Verification (after the reboot)

1. Shim on device: `adb shell su -c 'sha256sum /vendor/lib64/hw/hwcomposer.mtk_common.so'` -> `8d58ce25...ce2d`; `adb shell su -c 'magisk --list'`/Magisk app shows 0.1.61.
2. Knob: `adb shell su -c 'getprop vendor.debug.hwc.shim.pixel_interp'` -> `2` (unrooted `getprop` reads empty).
3. Retetra: `adb shell su -c 'setprop vendor.debug.hwc.shim.gc16_req $(date +%s)'` on a static page, then `adb logcat -d | grep -E "retetra|full refresh"` -> `retetra: 1860 rows ... interrupted=n` and `full refresh (settled) ... retetra=1860` (first pass after boot; later bumps log `retetra: 0 rows` / `retetra=0`, rate-limited).
4. Tile: open the shade; Blend shows "on". Tap -> "off", `getprop` 0 and logcat shows a full-refresh with `retetra=-1`; tap -> "on", getprop 2 and a retetra pass. Color tab chip follows the tile.
5. Persistence: set Blend off, reboot, `getprop` still 0 and tile "off". Then set on, reboot -> 2. (Before the first tile touch the pref does not exist and the module's 2 is used.)
6. Sanity: page turn / scroll feel unchanged, Pen drawing unchanged (no `retetra` lines in a Pen-mode app: `retetra: skipped (... Pen mode)`).

## Rollback

```
adb push work/module/b1051c-eink-compat-v0.1.60.zip /data/local/tmp/
adb shell su -c 'magisk --install-module /data/local/tmp/b1051c-eink-compat-v0.1.60.zip'
adb shell svc power reboot
adb install -r -d work/app/einkctl-0.16.1.apk      # -d: version downgrade 81 -> 80
```
Verify shim sha `11b911a5...01e164b9e` and `getprop vendor.debug.hwc.shim.pixel_interp` empty/unset (0.1.60 has no knob; the 0.16.1 app ignores the pref). Optionally remove the tile entry from the layout (`set-tiles` without `TilePixelInterp`). Note: a Magisk-app update of 0.1.61 to a higher vc is unaffected; a downgrade to 0.1.60 through `--install-module` works because the zip is installed explicitly.
Quick disable without rollback: `su -c 'setprop vendor.debug.hwc.shim.pixel_interp 0'` (runtime) or the Blend tile.

## What payload.json needs for the next ROM build (not edited)

- `modules/10-b1051c-eink-compat-v0.1.60.zip` entry (lines ~65-66): dest -> `modules/10-b1051c-eink-compat-v0.1.61.zip`, src -> `work/module/b1051c-eink-compat-v0.1.61.zip`, sha256 prefix `9f178a324a1a75a4`.
- `apps/org.b1051c.einkctl.apk` entry (line ~103): src `work/app/einkctl-0.16.0.apk` -> `work/app/einkctl-0.16.2.apk`, sha256 prefix `cfc9dc5b57a75f56`. (0.16.1 was never in payload.json; it is live on the tablet.)
- `work/rom/defaults/system/apply-system-defaults.sh` (changed, listed in payload via the defaults entries; its payload sha256 prefix, if recorded, must be refreshed) and `ROM-DEFAULTS.md`.
- Release/updateJson: set the real tag in `work/rom/updates/b1051c-eink-compat.json` (`TAG-TBD`) and attach `b1051c-eink-compat-v0.1.61.zip` to that release; every public push needs the owner's OK.
- Not tested: clean install with the new module + a first boot without the einkctl pref (module default path); the persistence test (verification 5) is only host-reasoned.
