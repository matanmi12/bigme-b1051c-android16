# Scroll refresh tile (E-Ink Control 0.15.26, vc 76)

Built 2026-11-28, source + local build only. Not installed, not published.
APK: work/app/einkctl-0.15.26.apk (sha256 8590243bcd73db596e1c3eb5bcf3fd10dc11a4ea087f2c4ac7bcb51d0994300d).

## The knob
`vendor.debug.hwc.shim.scroll_clean`, read live by the HWC shim: what happens when a finger scroll ends in a quality mode (HD 256, Regal).
- 2 = redraw the frame in the app's own mode, no flash (module boot default, tile subtitle "Redraw")
- 1 = full refresh, GC16, one flash (the shim's code default, "Full refresh")
- 0 = vendor only, no extra clean-up ("Off")

## Behaviour
- Tile "Scroll refresh", tap cycles Redraw -> Full refresh -> Off -> Redraw. Subtitle = state (also the TalkBack state description); tile is active for 1 and 2, inactive for Off.
- Global, not per app. Same setting as a radio group in the main screen, under the Fast/Extreme scroll options.
- Pref `scroll_clean` (int, default 2 = module value). Eink.applyScrollClean runs from applyAll (boot, app start) but writes the prop only if the pref exists, so the module's boot value is never overwritten until the owner changes it once. After that the chosen value is re-applied at every boot.
- Turbo tile and everything else untouched.

## Device step (needs owner approval)
1. `adb install -r work/app/einkctl-0.15.26.apk` (same debug key as 0.15.25, update in place).
2. Add the tile: edit the QS list with `cmd statusbar set-tiles` (a `settings put sysui_qs_tiles` is reverted on A16). Read the current list first and append `custom(org.b1051c.einkctl/.TileScrollClean)`.
3. Check: tap the tile, then `getprop vendor.debug.hwc.shim.scroll_clean` (as root) shows 1, 0, 2 in turn; reboot and confirm the value persists.
