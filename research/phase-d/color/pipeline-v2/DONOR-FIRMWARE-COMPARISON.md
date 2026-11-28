# Donor firmware comparison: stock B1051C Pro 4.9.0 vs HiBreak Pro Color B651 CN 3.4.6 vs B6 Color 2.2.6

Offline analysis of public OTA packages. No device was touched. Raw material: `donor-raw/` (FACTS-*.md, COMPARE.md, *-shaders.txt, TEXT-ENHANCE-NOTES.md); extracted files under work/donor/.
"VERIFIED" = read from files with a command; "HYPOTHESIS" = inference, marked as such.
Line references "B651:n" / "B6:n" / "stock:n" are lines of `donor-raw/b651-cn-3.4.6-shaders.txt`, `b6color-2.2.6-shaders.txt`, `stock-shaders.txt`.

## 1. Firmware identities (VERIFIED)
| | stock B1051C Pro 4.9.0 | B651 CN 3.4.6 | B6 Color 2.2.6 |
|---|---|---|---|
| source | our ext4 images (work/super/*_b.img) | B651_CN_3.4.6-OTA-FULL.zip | B6_COLOR_2.2.6-OTA-FULL.zip |
| size | n/a | 2,568,381,284 (matches expected) | 2,687,399,173 (matches expected) |
| MD5 | n/a | 7b21b7069c315b7c9b02472420c542a7 (MATCH) | c8f9b185dfe595de4844b822a68b4536 (MATCH) |
| system fingerprint | alps/sys_mssi_64_cn_armv82/...:14/UP1A.231005.007/mp1V328:user/dev-keys | Bigme/HiBreak/Smartphone:14/UP1A.231005.007/1781167373:user/release-keys | Bigme/HiBreak/Smartphone:14/UP1A.231005.007/1739236620:user/dev-keys |
| security patch | 2023-12-05 | 2026-03-05 | 2025-01-05 |
| OTA post-timestamp | n/a | 1788174490 | 1778669120 |
| vendor | Android 12 (mp1V15125), MT6877 | MT6877 (hwcomposer.mt6877) | MT6765 (hwcomposer.mt6765) |
| filesystems | ext4, system-as-root | ext4, system-as-root | ext4, system-as-root |
Payload partitions: both OTAs carry boot, dtbo, lk, vbmeta*, system, system_ext, product, vendor (B651 also md1img, scp, spmfw, sspm, tee, cam_vpu1-3, dpm, mcupm, gz, pi_img, preloader_raw; B6 also preloader). Neither has vendor_boot or super.
B6 Color is a different SoC (MT6765); it is not directly comparable for hwcomposer and kernel.
Tools: payload-dumper-go 2.1.0, e2fsprogs/debugfs 1.47.4, erofs-utils 1.9.4 (not needed, no erofs), pyelftools 0.33, Python 3.14, numpy 2.4.4, Pillow 12.2.0.

## 2. Component table (sha256 prefix / GNU BuildID prefix)
| component | stock | B651 | B6 Color |
|---|---|---|---|
| /system/bin/surfaceflinger | fa732a2b034e / 684e5076 | DIFFERENT acf3fe6afbd0 / a6088e1f | DIFFERENT e94a0187449c / 47fc6eba |
| /vendor/lib64/hw/hwcomposer.mt6877.so | 93cd2430c420 / bdef0c8d | DIFFERENT 9540a1e1d456 / 90784de5 | absent (SoC has mt6765) |
| /vendor/lib64/hw/hwcomposer.mt6765.so | absent | absent | present 07afd126e02a / 8dac280c |
| /vendor/lib64/libimage_process.so | f9f133aaa37a / c3af3f6e | identical | identical |
| /system/etc/g_c001 | 40ebd186efea | identical | identical |
| /system/etc/g_c002 | 09007879a113 | identical | identical |
| /system/eink_key | 69804441c70e | identical | identical |
| /system/etc/display_policy | f2aaecd228c1 (206 entries) | DIFFERENT (235) | DIFFERENT (279) |
| /system/build.prop | af0fbba49739 | DIFFERENT | DIFFERENT |
| /vendor/build.prop, /product/etc/build.prop, /system_ext/etc/build.prop | - | DIFFERENT (all three) | DIFFERENT (all three) |
| /system/etc/init/init.eink.rc | aa5214c3aab2 | DIFFERENT | DIFFERENT |
| /system/etc/init/xrzUpdater.rc | 966f8c44b81e | identical | identical |
| lib/lib64 libxrzRender, libxrzUtil | - | identical | identical |
| lib/lib64 libSurfaceFlingerProp | - | identical | DIFFERENT |
| lib/lib64 libXrzFramework_runtime, libXrzInput_jni.xrz, libXrzebook_jni, libxrz_predict, libHandwritten_jni.xrz | - | DIFFERENT (all, both bitnesses) | DIFFERENT except lib32 libHandwritten_jni.xrz (identical) |
| framework.jar sha256 prefix | 1dfa0c9afefd | 7d8bcc1e72e9 | 48598706511f |
| services.jar sha256 prefix | 26bcddf2e9be | 590e0a3e5aef | 39217f397d25 |
Full hashes: the FACTS-*.md files. No libs other than the ones listed in the FACTS files mention vendor.xrz./EffectHandler (only libbootanimation.so in both donors for the content scan).
Stock cross-checks (VERIFIED): our work/shim/lut/g_c001.bmp, g_c002.bmp, work/vendor_files hwcomposer.mt6877.so and libimage_process.so equal the picked stock files (see FACTS-stock).

## 3. Shader comparison (surfaceflinger SkSL, VERIFIED from strings)
Three binaries searched for every string containing: createProcessShader, createProcessShader2, textEnhance, colorMode, saturation, half4 main, uniform shader/float, lutMap, g_c00, dither, vendor.xrz, enable_gpu_image_process.

### 3.1 createProcessShader* log/format strings per binary (whole-binary string dump)
- stock 4.9.0: `%s(), createProcessShader: colorMode=%d,saturation=%d,contrast=%d,brightness=%d`; `%s(), createProcessShader failed`; `createProcessShader`; `%s(), createDitherShader fail`; `createDitherShader`.
- B651 3.4.6: `createProcessShader0`; `%s(), createProcessShader0: isTextPara=%.4f`; `%s(), createProcessShader0 failed`; `%s(), createProcessShader failed`; `createProcessShader`; `colorTableEn` (right after createProcessShader0); `ditherEn`; `lightLimit`; `createDitherShader` strings. The "colorMode=%d,saturation=%d,contrast=%d,brightness=%d" log string is GONE.
- B6 Color 2.2.6: the same set as B651 (createProcessShader0, its isTextPara log, its failed log, createProcessShader failed, createProcessShader).
- `createProcessShader2`: 0 occurrences in all three. `textEnhance`: 0 in stock, present in both donors.
- Naming note (VERIFIED): the text/highlight shader is the one called "createProcessShader0" (isTextPara is its only parameter in the log).

### 3.2 stock 4.9.0 colour shader (stock:407-498), processing order
1. `colorMode != 2`: contrast (`gamma = 1.001 - contrast/100; c = 1 - pow(1-c, gamma)` per channel, stock:447-452), brightness (`gamma = 1.001 - brightness/100; c = pow(c, gamma)`, stock:454-459), HSL saturation boost (stock:461-488, `alpha = 1/(alpha+0.0001)-1; rgb += (rgb-L)*alpha`).
2. `if (saturation > 0) rgb = lutMap(rgb)` (stock:491-493). The LUT is applied ONLY when saturation > 0.
3. return clamp(rgb).
lutMap (stock:415-440): `blueColor = b*63`; slice1 = floor(blueColor), slice2 = ceil(blueColor); quad = (idx mod 8, idx div 8); `texPos = quad*64 + 63*(r,g)`, NO +0.5; two `ColorTable.eval` fetches mixed with `fract(blueColor)`; clamp. (Note: when blueColor is an exact integer, ceil = floor and the mix is a no-op.)

### 3.3 B651 3.4.6 colour shader (B651:190-243, verbatim in the shaders file), processing order
Uniforms: DataInput, ColorTable, `colorTableEn`, BayerMap, `ditherEn`, const TOTAL_SLICES = 64.
1. `if (colorTableEn > 0)`: LUT lookup (approx. B651:197-221):
   - `blueIndex = color.b*63; slice1 = floor(blueIndex); slice2 = min(slice1 + 1.0, 63)` (always floor+1, capped; when blueIndex is an integer, fract = 0 so slice1 is used alone).
   - `quad = (mod(slice,8), floor(slice/8))`; `rgOffset = color.rg*63 + 0.5`; `uv = quad*64 + rgOffset` (cell-centre +0.5 on R and G, which stock lutMap does not have).
   - `color.rgb = mix(ColorTable.eval(uv1).rgb, ColorTable.eval(uv2).rgb, fract(blueIndex))`; clamp.
2. Dither (approx. B651:223-240), after the LUT:
   - `ditherEn == 1`: `nc = 7.0; rgb = floor(rgb*nc + bayer)/nc` (7 steps per channel = 8 levels; the in-source comment says "256 dither"; bayer = `BayerMap.eval(coord).r`).
   - `ditherEn == 2`: `stretched = clamp((rgb - 0.125)/0.75, 0, 1); safeBayer = mix(0.005, 0.995, bayer); rgb = step(vec3(safeBayer), stretched)` (binary 1-bit per channel threshold against the Bayer tile).
   - otherwise no dither.
3. return clamp(rgb), alpha unchanged.
There is NO contrast, brightness, saturation or colorMode code in this shader and no `lutMap` function. A separate shader (B651:265-280) contains only the `ditherEn == 2` branch (same formula).
`textEnhance`/`highlightLimit` live in another shader (3.5).
LUT gating changed: the table is gated by `colorTableEn` (not by saturation > 0).

### 3.4 B6 Color 2.2.6 colour shader (B6:633-735)
Structure and lutMap are the same as stock (same blue-tile math, `63*r`, `ceil`, no +0.5, still `if(saturation>0) lutMap`). Changes are the contrast/brightness/saturation lines, verbatim side by side:
```
stock (stock:447-459)                          B6 2.2.6 (B6:677-695)
if(contrast>0){                                if(contrast>0){
  float gamma = 1.001-contrast/100.0;            float luminance = dot(color.rgb, vec3(0.2126, 0.7152, 0.0722));
  color.r = 1-pow((1-color.r), gamma);           float baseGamma = max(0.5, 1.0 - (contrast * 0.01));
  color.g = 1-pow((1-color.g), gamma);           float adjustedGamma = mix(baseGamma * 1.5, baseGamma, luminance);
  color.b = 1-pow((1-color.b), gamma);           color.rgb = 1.0 - pow(1.0 - color.rgb, vec3(adjustedGamma));
}                                                color.rgb = clamp(color.rgb, 0.0, 1.0);
                                               }
if(brightness>0){                              if(brightness>0){
  float gamma = 1.001-brightness/100.0;          float gamma = 1.001-brightness/100.0;
  color.r = pow(color.r, gamma);                 color.rgb = pow(color.rgb, vec3(gamma));
  (g, b likewise)                              }
}
```
Functional differences (arithmetic on the source):
- Contrast gamma is now per pixel: `luminance` is the Rec.709-weight dot of the pixel's own (pre-contrast) rgb; `adjustedGamma = baseGamma*1.5 + (baseGamma - baseGamma*1.5)*luminance`, i.e. 1.5x baseGamma at luminance 0 and 1.0x baseGamma at luminance 1. The curve is the same `1 - pow(1 - c, gamma)` form applied to all three channels with the same gamma. For gamma < 1 the result is <= the input (it darkens, more strongly for smaller gamma), so dark pixels (luminance near 0) get the weaker adjustment and bright pixels the stronger one.
- baseGamma is floored at 0.5 (stock gamma can go down to 0.001 at contrast 100).
- Saturation (B6:697-725): same HSL algorithm, vectorised; division guards `max(value, epsilon)` / `max(2-value, epsilon)` with epsilon = 0.0001 (stock divides by value / (2-value) unguarded, then adds 0.0001 only in `1/(alpha+0.0001)`).
- Brightness: only vectorised, same formula.
- `main` returns float4 instead of half4 (cosmetic precision change).
- No Bayer/dither and no colorTableEn in B6.

### 3.5 textEnhance shader (both donors, absent in stock)
Full verbatim source: B651:10-181 / B6:10-181 (identical text). Summary in `donor-raw/TEXT-ENHANCE-NOTES.md`: a spatial filter (13-tap luminance edge detector, 5x5 darkest-pixel dilation, mix toward black) gated by `textEnhance > 0`, followed by a per-pixel `highlightLimit` (darkens pixels brighter than lum 0.5 by up to 50% x lightLimit/100; untouched at lum >= 0.98). It cannot be expressed as a per-colour LUT because it reads neighbouring pixels.

### 3.6 What decides colorTableEn / ditherEn, and where per-pixel saturation lives in B651 (partly unresolved)
VERIFIED from the full string dump of the B651 surfaceflinger:
- The uniform-name strings `saturation`, `contrast`, `brightness` exist in the stock binary and DO NOT exist in B651; `colorMode` is still present as a bare string but no SkSL uses it; `1.001`, `min_value`, `increment` (SkSL fragments) occur 0 times in B651 (stock 2/3/4).
- So per-pixel saturation/contrast/brightness math is NOT present in B651's surfaceflinger SkSL: not in the colour shader, not in the text shader, not assembled from pieces (searched for `gamma`, `pow(`, `min_value`, `increment`; only libtonemap HLG gamma matches).
- The properties `vendor.xrz.global_contrast`, `global_color_enhance`, `global_brightness_level`, `global_color_mode`, `global_text_enhance`, `light_limit_level`, `gpu_dither` are still strings in the binary, and `persist.sys.sf.color_saturation` still exists; hwcomposer still has `vendor.xrz.driver_color_enhance`, and libimage_process.so (identical to stock) has `process3DLUT`, CubeLUT and `contrast_task0-3`.
- The kernel (section 7) still carries the "set saturation" and "global_dither" e-ink driver interfaces.
- HYPOTHESIS: contrast/brightness/saturation are applied somewhere other than the surfaceflinger SkSL (hwcomposer/libimage_process or the kernel e-ink driver) or are no longer applied. The strings cannot say which, nor what sets colorTableEn or ditherEn (no log/format string sits next to them). Disassembly would be needed.
- OPEN POINT, LUT loading: the B651 surfaceflinger contains no `g_c00` or any LUT file path string (stock and B6 do: `/system/etc/g_c001`, `/system/etc/g_c002`). No file in B651's extracted /system/etc, lib, lib64, bin and vendor trees references `g_c00` except system_ext file_contexts (same in stock). The two g_c files still ship byte-identical. How B651 creates the `ColorTable` shader is therefore not visible from strings (Java/app side, another path scheme, or an embedded table are all possible; not checked: framework jars, apps, odm).
- Sampling/filter options of the ColorTable image are C++ arguments and not visible in strings for any of the three binaries.

## 4. LUT files (VERIFIED)
- g_c001 and g_c002 are byte-identical in both donors (sha256 40ebd186efea..., 09007879a113...). Both are BMPs: 512x512, 32 bpp, bottom-up (positive height), BITMAPINFOHEADER, data offset 54, file size 1,048,632. Differing pixels: 0.
- No additional LUT-like assets in either donor (no other ~1 MB BMP, no .cube/.3dl, no new g_c*; searched the extracted /etc, /lib, /lib64, /bin trees of system, system_ext, product and vendor for ~1 MB BMPs and for names g_c*, *lut*, *.bmp, *.cube, *.3dl; app APKs and framework jars were not searched).
- libimage_process.so (CubeLUT/process3DLUT code) is byte-identical to stock in both donors.

## 5. Properties: colour/preset defaults (VERIFIED, filtered build.prop keys; values shown only where any differ)
| property | stock 4.9.0 | B651 3.4.6 | B6 Color 2.2.6 |
|---|---|---|---|
| ro.vendor.xrz.default_color_enhance | 70 | 30 | 70 |
| ro.vendor.xrz.default_contrast_level | 0 | 20 | 0 |
| ro.vendor.xrz.default_brightness_level | 0 | 20 | 0 |
| ro.vendor.xrz.default_bleach_bg_color | 10 | 0 | 10 |
| ro.vendor.xrz.default_anti_alias | 0 | 1 | 1 |
| sys.maga_color_enhance / contrast / brightness | 70 / 0 / 0 | 50 / 25 / 20 | 80 / 0 / 0 |
| sys.comic_color_enhance / contrast / brightness | 90 / 90 / 0 | 60 / 30 / 20 | 90 / 90 / 0 |
| sys.video_color_enhance / contrast / brightness | 70 / 0 / 0 | 30 / 20 / 20 | 80 / 0 / 0 |
| sys.{maga,comic,video}_text_enhance | absent | 0 | absent |
| ro.vendor.xrz.default_text_enhance | 0 | 0 | 0 |
| ro.vendor.mtk_pq_color_mode | 3 | 3 | 1 |
| vendor.xrz.hwc.image_smoothing_suppoort | 1 | 0 | 0 |
| vendor.xrz.disable_eink_vsync / _for_fast | 1 / 1 | 1 / absent | 0 / absent |
| vendor.xrz.light_limit_level | 0 | absent in build.prop (string in SF) | 0 |
| persist.vendor.xrz.fps / fps_high / fps_low | absent | 120 / 50 / 40 | absent |
| ro.vendor.xrz.support_eink_animation | absent | 1 | absent |
| ro.vendor.xrz.display_policy_version | 6 | 12 | 10 |
| ro.vendor.xrz.pen_type / support_sunina_hw / normal_standby_enable | 1 / 1 / 1 | 3 / 0 / 0 | 0 / 0 / 1 |
Same in all three (examples): default_anti_flicker, default_refresh_mode, default_refresh_frequency, default_auto_clean, default_text_plus, regal_support, enable_gpu_image_process, hwc.color_restoration_suppoort, mtk_disp_color_support.
Facts only: in B651 the preset/default "color enhance" values are lower than stock (70->30, 90->60, 70->50, 70->30) while contrast/brightness defaults are higher; in B6 Color the maga/video color_enhance presets are HIGHER (70->80) and the default is unchanged. The newer-firmware trend is therefore not uniform across the two donors.
Not shown by the strings: how `color_enhance` maps to the shader's `saturation` uniform.

## 6. display_policy seed (VERIFIED)
| | stock | B651 | B6 Color |
|---|---|---|---|
| entries | 206 | 235 | 279 |
| new keys vs stock | - | `app_text_enhance` (231 entries), `app_bleach_bg_color` (189) | `app_text_enhance` (1 entry, value 0) |
| app_text_enhance values | - | 0:17, 20:28, 30:36, 40:2, 50:26, 80:122 | 0:1 |
| app_bleach_bg_color | - | 0:182, 1:3, 30:1, 40:1, 45:2 | - |
| app_color_mode | 0:2, 3:11 | 0:2, 2:1, 3:11, 4:1 | 0:2, 2:1, 3:11, 4:1 |
| app_anti_flicker | 0:1, 1:12 (13 entries) | 0:37, 1:34 (71) | 0:93, 1:15 (108) |
| refresh_mode | 178:9, 179:5 | 178:9, 179:18 | 178:11, 179:15 |
| app_contrast | 189 entries (0:54, 30:67, ...) | 193 (0:49, 30:64, ...) | 256 (0:78, 15:66, 30:59, ...) |
| app_bleach_text_plus | 0:62, 1:124 | 0:100, 1:111 | 0:79, 1:186 |
| default-like entry (com.infinite.score, immutable 0) app_contrast | 30 | 30 (+ app_text_enhance 80) | 5 |
All files are plain JSON arrays of per-package objects keyed by package_name; no global default object. A B651 text-enhance default of 80 is the most common value (122 of 231).

## 7. hwcomposer / libimage_process (VERIFIED, strings and .dynsym)
- libimage_process.so: identical to stock in both donors (137 defined symbols).
- B651 hwcomposer.mt6877: 2401 defined symbols (stock 2322); only colour-name symbols new: `FbDevice::getSupportedColorMode`, `FbDevice::isDisp3X4DisplayColorTransformSupported`, `FbDevice::updateOverlayInputs/triggerOverlaySession` (with ColorTransform args), `FbDevice::updateDisplayResolution`; no stock-only symbols. New `vendor.xrz.*` names in hwcomposer: `persist.vendor.xrz.fps_high`, `persist.vendor.xrz.fps_low`, `vendor.xrz.cur_fps`, `vendor.xrz.disable_driver_commit`, `vendor.xrz.disable_image_copy`, `vendor.xrz.eink_animation_mode`; stock-only: `vendor.xrz.split_screen_show`.
- B6 hwcomposer.mt6765: 2088 symbols; its `vendor.xrz.*` name set equals stock mt6877's (28 names, none differ). Different SoC, otherwise not comparable.
- surfaceflinger `vendor.xrz.*` names: stock 8; B651 15; B6 12. New in B651: `persist.vendor.xrz.fps_high`, `antutu_test`, `cur_fps`, `debug_isText_para`, `global_text_enhance`, `gpu_dither`, `light_limit_level`. B6 has `antutu_test`, `debug_isText_para`, `global_text_enhance`, `light_limit_level` but not `gpu_dither`/`cur_fps`.
- Init: init.eink.rc differs in both donors (content not diffed here); xrzUpdater.rc identical.

## 8. Kernel strings (strings level only, no disassembly; VERIFIED)
Source: boot.img of each OTA (header v2, page 2048; kernel gzip-compressed, decompressed with zlib; raw ARM64 Image, magic "ARMd" at +56). No vendor_boot in either payload. Stock: ~/Desktop/Bigme/research/phase-d/pen/kernel/bin/Image (read-only). B6 Color is MT6765: not directly comparable.
| | our stock kernel | B651 3.4.6 | B6 Color 2.2.6 |
|---|---|---|---|
| Linux banner | 4.19.191 ... #1 SMP PREEMPT Wed Mar 18 20:50:16 CST 2026 | 4.19.191 ... #1 SMP PREEMPT Mon Aug 31 16:03:20 CST 2026 | 4.19.191 ... #9 SMP PREEMPT Wed May 13 21:48:28 CST 2026 |
| e-ink driver version pieces | `v5.03` + `_20260301` | `v5.19` + `_20260521` | `v4.76` + `_20260303` |
| eink_color_mapping / _AIE / eink_process_color_neon / set_eink_dither | 0 / 0 / 0 / 0 | 0 / 0 / 0 / 0 | 0 / 0 / 0 / 0 |
| eink_color_enhance_process | 3 | 3 | 4 |
| anti_flicker | 5 | 5 | 7 |
| global_dither | 2 | 2 | 4 |
| saturation | 9 | 9 | 11 |
| is_support_hyper_mode | 0 | 0 | 1 |
| regal | 17 | 17 | 22 |
The driver prints `Eink driver version %s%s`; the version text is two separate string constants, so pairing "v5.03" with "_20260301" (stock) matches your notes; the other two pairings are inferred the same way (each kernel has exactly one `_2026MMDD` and one `vN.NN` string near the driver code) - HYPOTHESIS for the pairing, VERIFIED for each string.
Raw search names `eink_color_mapping`, `eink_color_mapping_AIE`, `eink_process_color_neon`, `set_eink_dither` do not occur as strings in any of the three kernels.
E-ink strings in B651 not in ours (display/dither/waveform only; 33 each way): `eink_animation` family (`eink_animation`, `set/get_eink_animation`, `init_eink_animation_buffer`, `eink_animation_{up2down,down2up,left2right,right2left,tl2br,br2tl,tr2bl,bl2tr,circle,circle_inv}`), `hyper 4bit mode waveform ok/fail`, `sw_hyper_4bit_af_clr`, `sw_hyper_fast_4bit_af_clr`, `sw calc clean/enhance mode ... gpu_dither=%d`, `open sensor, disable dither mp` / `close sensor, enable dither mp`, an `update image:` log carrying `an=%d` (animation) and no `fd=`, TPS65185 power-pin `hxm add` logs. Stock-only vs B651: xrz_ws8100 SPI/calibrate strings, `hyper mode is not support for this platform`.
B6 Color (different panel/SoC; not comparable): has an SPI-flash waveform path (`spi read waveform`, `reload waveform`, `Eink flash`), `ddp_dither.c` DISP DITHER register dumps, `convert_8bit_to_4bit_for_regal`, `eink_aie_process`, `/vendor/system/eink_key`, `is_support_hyper_mode`.
Full string lists: work/donor/*/boot/*-eink-strings.txt and work/donor/kernel-stock-strings/.

## 9. External repositories reviewed
Read on 2026-11-28 through the public GitHub API (nothing cloned, no code imported). VERIFIED = quoted from the repository.

| Repository | HEAD read | License | What it adds for colour |
|---|---|---|---|
| joemk88/hibreak-android-auto-fix | `268745b9` (2026-07-14) | README says MIT, no LICENSE file | Documents a `textEnhance` pass (per-app value, default 70) and the binder call `setTextEnhanceForPackage` (34). No shader source, no colour formulas. Its name `createProcessShader2` is a log label; the binaries here call the shader `createProcessShader0` (section 3). |
| dianqk/LineageOS_gsi_HBPC (lineage-23.2) | `c1b0751b` (2026-10-31) | `hbpc/` Apache-2.0; no root license | `hbpc/BIGME-OTA.md`: OTA endpoints, the `B651 CN` / `NO_EEA_M2` / `EEA_M2` lines and the firmware URLs used here. Its GSI patches SurfaceFlinger with an own SkSL pass (neutral-gated text ink / paper white, Bayer quantization); no saturation stage, no LUT. |
| eckelhesten/BigmeHibreakPro-LineageOS | `3ba4c070` (2026-11-27) | Apache-2.0 | Black-and-white HiBreak Pro only. RenderEngine text/contrast passes for a mono panel; nothing on colour. |
| awong-dev/hibreak-pro-color | `4a65ee9e` (2026-09-17) | none | Origin of our shim. No commits since 2026-09-17; its shim does no colour processing. Kernel symbol and debugfs notes only. |
| marek-vybiral/bigme-ota-client | `db50aa68` (2026-04-12) | Unlicense | OTA request format. No identifiers for B6 Pro / B7 Pro Color / B6 Color. |
| daaaaan/bigme-b6-mt6765 | `a484abc8` (2026-03-22) | none | Root and setup guide for the B6 Color. Nothing on display or colour. |

None of the six contains a colour-enhancement algorithm, a LUT, or an OTA identifier for the B6 Pro. The B6 Pro firmware was not obtained and was not searched for again.

## 10. What this does and does not show
Shows (VERIFIED):
- The donor g_c001/g_c002 LUT files are byte-identical to ours; no new LUT assets exist in either donor.
- libimage_process.so is byte-identical to stock in both donors. B651's hwcomposer differs (new properties, e.g. disable_image_copy, fps, eink_animation_mode).
- Neither donor contains `createProcessShader2`. Both contain a `textEnhance` spatial-filter shader that stock lacks.
- B651 3.4.6 replaced the surfaceflinger colour shader: LUT sampling at cell centres (`rg*63 + 0.5`) where stock 4.9.0 uses `63*rg` (truncation), slice2 = min(floor+1, 63) instead of ceil, LUT gated by `colorTableEn` instead of `saturation > 0`, GPU Bayer dither modes (1: 8 levels per channel, 2: 1-bit threshold with 0.125..0.875 stretch), and no contrast/brightness/saturation code in the SkSL.
- Host-side context from the project (separate measured fact, PIPELINE-QUALITY-AUDIT.md section A, not from the donors): in our CPU port, truncating R/G while interpolating blue tints mid grays blue by up to 13/255 in the owner's daily look. The B651 shader's +0.5 form is the sampling variant that does not truncate; stock 4.9.0 and our port truncate.
- B6 Color 2.2.6 keeps the stock lutMap math (no +0.5) and changes only the contrast curve (luminance-adaptive gamma, floor 0.5) and division guards.
- Preset/default colour values: B651 lowers the color_enhance presets and raises contrast/brightness presets; B6 raises maga/video color_enhance; so "newer = lower saturation" holds for B651 only.
- Kernels: all three are Linux 4.19.191 with the same e-ink driver interface counts (B651 equals ours in every counted name); the driver version strings differ (v5.03_20260301 ours, v5.19_20260521 B651, v4.76_20260303 B6); B651 adds the animation interface and hyper-4bit waveform strings.
Does not show:
- Where B651 applies saturation/contrast/brightness (if it still does) or what sets `colorTableEn`/`ditherEn`: not in the surfaceflinger strings; needs disassembly of surfaceflinger/hwcomposer or runtime tracing.
- How B651 loads its colour table (no g_c00 path string).
- Sampling/filter options of the LUT image, and therefore whether the +0.5 is compensating for a nearest or linear sampler.
- Anything about the panel, waveform files or front light: nothing in these strings identifies a panel, waveform or front-light difference, so hardware causes are neither confirmed nor excluded. The e-ink driver version strings differ, which is a software fact only.
- Any claim that a difference improves colour; no rendering, measurement or on-device test was done with donor code.
- Whether the property defaults are actually consumed the way their names suggest.
