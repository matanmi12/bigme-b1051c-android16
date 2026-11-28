# b1051c-eink-compat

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
