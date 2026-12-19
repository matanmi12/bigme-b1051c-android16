# b1051c-eink-compat

## 0.1.67

Same as 0.1.66 plus two small display-layer changes; no new settings. Works with E-Ink Control 0.16.11.

- GPU rendering engages faster: after the screen stops changing, the GPU color pass finishes its start-up self-tests in about half a second instead of 20-50 seconds, and it does this without any extra panel update (no flash).
- Log cleanup: an expected GPU probe failure at start-up is now logged as information instead of an error.

## 0.1.66

Needs E-Ink Control 0.16.11 (the APK is attached to release v1.2-20261214; install it over the existing app, your settings are kept). Includes 0.1.61 (Blend, below) and everything from the unreleased 0.1.62 to 0.1.65.

- GPU rendering (optional, ON by default with E-Ink Control 0.16.11): the color conversion runs on the GPU, which takes about half of the composer's CPU load. Turn it off in the Motion tab of E-Ink Control or with the Quick Settings tile. The module publishes a capability flag (`vendor.debug.b1051c.gpu_cap 1`) so the app offers the switch; with an older module the switch shows unavailable. The GPU clock is raised only while you touch the screen. Normal reboots and shutdowns do not trigger the guard. If the display composer crashes while GPU mode is on, GPU mode switches itself off and stays off until you tap the tile or chip again (the app shows "Turned off after a display crash. Tap to try again."). Arming can take 20-50 s on a still screen.
- Pen scrolling now triggers fast scroll (before, only the finger did). The pen's default scroll mode is Fast.
- Separate scroll modes for finger and pen: Off, Clean, Fast, Extreme, global and per app (set in E-Ink Control 0.16.11).
- Smoother scrolling: the vendor's fixed 120 ms wait per frame is removed in the fast modes (about 25-30 updates per second instead of 6; `vendor.debug.hwc.shim.scroll_wait_ms`, -1 = stock).
- Tear fix: the client target is snapshotted during the color pass, so scrolling no longer shows torn frames (`ct_snap`).
- Faster color pass with the same output (scrolling about 10 ms instead of 18 per frame).
- Blue gamut fix: no dark band or jump in the blue ramp when Color boost is on (`gamut_scan`).
- Smoothing in HD 256 / Regal uses a blue-noise mask dither (`smooth 2`) by default; `smooth 1` (Floyd-Steinberg) stays selectable.
- Blend (smoother gradients when the screen is still) stays on by default.

The note under 0.1.60 about the stock color tables still applies if you have not sent the files yet.

## 0.1.61

Blend: smoother color gradients once the screen settles. On by default. The display layer converts colors per pixel with a tetrahedral lookup, but only in the settled pass (the full refresh after a pause, the end of a scroll, wake-up). Page turns, scrolling, keyboard, video and the pen are not slower and look the same as before; in Pen mode Blend is off. Switch it off with the new Blend tile in E-Ink Control 0.16.2 (Quick Settings) or with `vendor.debug.hwc.shim.pixel_interp 0`. Everything else is 0.1.60, including the note below about the stock color tables.

## 0.1.60

**Read before you update: the module no longer contains the two stock color tables of the firmware (they are Bigme's). It loads them from files on the tablet.** If you update without sending the files, the stock-table step of the color pipeline is skipped and colors are paler (pastels, skin tones) until you do. Nothing breaks; the log shows one warning.

Send the files once, from your own stock backup, with the tablet connected over USB (USB debugging on), then restart the tablet once:

`python inkognito.py luts --backup <the backup folder made by "install"> --push`

(or `luts --system-img <stock system image> --push`, or `luts --bmp-dir <folder with your stock g_c001 and g_c002 files> --push`; `inkognito.py` is in the InKognito download). The command checks both tables against the SHA-256 of firmware B1051C_R_4.9.0 and refuses anything else. At the next start the module checks the files again, keeps its own copy and installs it for the display layer; the copy stays through later module and ROM updates. Easiest order: send the files first, then update the module, then restart once.

Everything else is 0.1.59 (the time of sleep drawn with outline and glow, B6 contrast, color pipeline v2).

## 0.1.59

The time of sleep on the sleep screen is drawn with the same outline and soft glow as the date line, so it stays readable over a picture. Works with Lock & Sleep 0.3.2 or newer; with older versions of that app nothing changes. Display, color and refresh behavior are the same as in 0.1.58.

## 0.1.58

B6 Color: luminance-adaptive contrast in the color table. Midtones and shadows get more separation while highlights stay clean. On by default; set `vendor.debug.hwc.shim.con_b6 0` to get the 0.1.57 look.

## 0.1.57

Text enhancement (optional, off by default): crisper, slightly darker text edges in HD 256 / Regal; colors and images untouched. It adds roughly 40 ms to a full-page refresh; enable with `vendor.debug.hwc.shim.text 50` (0-100).

## 0.1.56

Color pipeline v2: richer, better-separated colors. Saturated colors are compressed into the panel's range instead of being clipped per channel (greens, oranges and reds keep their gradients), and the stock color table is sampled smoothly (neutral grays, smoother pastels). The color tables now build on all color threads.

- New shim knobs `vendor.debug.hwc.shim.gamut` and `vendor.debug.hwc.shim.lut_interp`, on by default. Set either to 0 to get the previous look.
- `scroll_clean 2` is now part of the module defaults.
- New performance knob (off by default).

## 0.1.55 (InKognito beta 1)

Display layer (HWC shim, input helper, props). Same code as 0.1.54 (keyboard refresh handling); adds the update link so later versions can be installed from the Magisk app.
