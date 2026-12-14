# E-Ink Control 0.16.4 (versionCode 83): Smooth scroll

Built 2026-12-08 on the host. Not installed, not published, payload.json/rom/docs untouched.

## Added
- Pref `smooth_scroll` (boolean, default ON) -> `vendor.debug.hwc.shim.scroll_wait_ms` 0 (on) / -1 (off).
- `Eink.applySmoothScroll`, called from `Eink.applyAll` (boot / app start) and on every toggle. Unlike Blend it is applied always, even before the user touched it, so default ON holds regardless of module boot script. `ct_snap` is not touched (module sets it).
- Chip "Smooth scrolling" on the Motion tab (below "Scroll refresh"), note: "about 25 screen updates per second instead of 6. Uses more battery while the screen is moving. Needs module 0.1.62 or newer."
- QS tile `TileSmoothScroll`, label "Smooth" (string `tile_smooth`), subtitle on/off, icon `ic_tile_smooth.xml` (new simple vector: down arrow + motion dots). Added to the manifest like TilePixelInterp (there is no other tile list in the app; users add it in the QS editor).
- No per-app override (Blend has none either; the knob is global).
- Older module: the prop is never read, so setprop is harmless (same as other knobs). The chip would show ON without effect; the note says module 0.1.62+ is needed (the app has no module-version check anywhere).

## Files
`src/org/b1051c/einkctl/TileSmoothScroll.java` (new), `Eink.java`, `TabMotion.java`, `AndroidManifest.xml`, `res/values/strings.xml`, `res/drawable/ic_tile_smooth.xml` (new). Diff: `einkctl-0.16.4.diff`.

## Build
`VERSION_NAME=0.16.4 VERSION_CODE=83 work/app/einkctl/build.sh` -> `work/app/einkctl-0.16.4.apk`, sha256 b8530aa22dc80c93fad83c072df4c3a15f8489ab73ab3717f98d831097e8f3d0, signed with the existing debug.keystore (apksigner verify ok). The project has no lint/unit tests; javac + aapt2 compile clean.

## Install / verify
`adb install -r work/app/einkctl-0.16.4.apk`; open Motion tab, toggle "Smooth scrolling", then `su -c getprop vendor.debug.hwc.shim.scroll_wait_ms` (0 on, -1 off). Edit QS tiles, add "Smooth", tap it and re-read the prop. Reboot: value follows the pref.

## Rollback
`adb install -r work/app/einkctl-0.16.3.apk` (same signing key; downgrade needs `-d`).

## Not done
On-device test; module-version hint; per-app rows; final label wording is open (tile "Smooth", chip "Smooth scrolling").
