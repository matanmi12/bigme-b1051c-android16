# Device eye test of seven looks via `shim.cal` (plan, nothing run yet)

Prepared 2026-11-28 on the Mac only. No adb, no device access happened while preparing this. Everything is in
`work/design/color-baseline/v2/kit/`: `luts/*.lut` + `luts/MANIFEST.json` (`make_kit.py`), `preview/index.html`
(`make_preview.py`), `look_ab.sh` (only syntax-checked and dry-run).

## What the test shows

The shim's `vendor.debug.hwc.shim.cal N` (N > 0) loads `/data/vendor/b1051c/color/cal.lut` (33^3 x RGB8, 107,811 bytes)
and uses it instead of the normal stages; it re-reads the file only when N changes to a new value; N = 0 is the
normal look; the prop is runtime-only. So any look expressed as a 33^3 table can be seen on the real panel with no code
change. Cost at runtime: none (same 3D-table path as today).

| name | what | file |
|---|---|---|
| today | the owner's daily look. On the device the reference is **cal 0**, no file | - |
| today33 | golden `today` exported as 33^3: checks that the 33^3 route is a fair way to show the others | luts/today33.lut |
| g4 | `G4_x120_150`: today with gradients restored | luts/g4.lut |
| g4n | `G4_x120_150+L`: g4 plus tetrahedral stock-LUT sampling (neutral grays) | luts/g4n.lut |
| g3 | `G3_k75_p60`: soft knee, lightness moves toward the cusp | luts/g3.lut |
| pa | panel-aware A (`color_cl2_a1_g0.25_b1_today_m1.2_dk20-45`) | luts/pa.lut |
| pf | panel-aware F (`color_cl2_a0.5_g0.25_b1_today_m1.1_dk20-60`) | luts/pf.lut |
| cl2b | the rejected hue-accurate table, as a control | luts/cl2b.lut |

## Needs the owner's approval before anything is run

1. Creating `/data/vendor/b1051c/color/` (root, 0755; it does not exist now).
2. Pushing seven 108 KB files into it (`look-<name>.lut`, root 0644; md5 checked against MANIFEST; SELinux type
   must read `vendor_data_file`, the script stops and does not fix it if not).
3. A runtime-only prop `vendor.debug.hwc.shim.cal` (a new value on every switch). Also two small helper writes inside
   that directory: `cal.lut` and a `.seq` high-water mark (so a value is never reused after `off`).
4. The usual session props of the earlier A/B rounds are NOT touched by the script: front light, Regal 180, `smooth`,
   one full refresh (GC16) after each switch (e.g. the `gc16_req` bump of `ab.sh`). Use the same methods as before; they
   need the same approval as then.

No reboot, no partition write, no `setenforce`, no restorecon/chcon, no composer restart. The script prints one
`settings-changes.log` line per mutating step; paste it yourself.

## Commands (run on the Mac, exactly one InKognito tablet identified; the phone may stay attached)

    kit/look_ab.sh --dry-run push     # always look first
    kit/look_ab.sh status             # read-only
    kit/look_ab.sh push
    kit/look_ab.sh set today33        # then g4, g4n, g3, pa, pf, cl2b
    kit/look_ab.sh set today          # = cal 0 (also: off)
    kit/look_ab.sh clean              # cal 0, then removes look-*.lut, cal.lut, .seq (asks y/N; directory stays)

## Rollback

`look_ab.sh off` (cal 0) returns to the normal look instantly; a reboot also does (the prop is runtime-only);
`look_ab.sh clean` removes every file this test created (the empty directory stays; remove it by hand if wished).

## Eye-test protocol

- Content: the baseline card PNG used for earlier A/B rounds (Gallery, full screen), one comic page, one photo,
  one text page (black and gray text on cream).
- Fixed for the whole session and written down before the first look: refresh mode Regal 180
  (`vendor.xrz.global_refresh_mode 180`), `smooth 1` as in daily use, **front light** (record cold/warm values),
  same content position. Do one full refresh (GC16) after every switch, wait for it to settle, then look.
- **Light:** pa and pf were built for the Color front-light preset (cold 196 / warm 202); the owner's saved light is cold 212 /
  warm 0. Judge pa/pf under the Color preset (a second pass of all looks under the Color preset is useful). Under the daily light pa/pf may
  look wrong (color cast); that would not be a verdict on the table.
- Order: (1) **cal 0 vs today33** first, same content, as a method check. If they look different, stop and
  say how: the 33^3 route is then not a fair way to show the rest (see "Fidelity" below). (2) g4, g4n, g3, pa, pf, cl2b.
  Blind if possible: a helper picks the order, writes it down, and the viewer does not see the name (the script prints the
  name; have someone else run it, or shuffle and note the order in a sealed file).
- Switching between two looks: `set <name>` each time; `off` between rounds if the look is hard to compare.

### What to look at, per look

reds (card cc15, hue row 0 and 330, comic house); orange vs red-orange (hue 30, comic sun); the three greens (hue 90/120/150
and the comic hills); skin row and photo skin; pastels (hue row 2, S=.5; photo highlights); gradients and flat areas (comic sky,
halftone, photo sky: banding, steps, flat runs); gray ramp and cream (tint, neutral); text (black and gray text on cream:
fringe, weight). Also overall: too pale / too loud, anything that looks wrong at a glance.

### Results (fill in; 1 = bad .. 5 = good, plus a one-line note)

| look | reds | orange | greens | skin | pastels | gradients | grays | text | overall | note |
|---|---|---|---|---|---|---|---|---|---|---|
| cal 0 (today) | | | | | | | | | | |
| today33 | | | | | | | | | | |
| g4 | | | | | | | | | | |
| g4n | | | | | | | | | | |
| g3 | | | | | | | | | | |
| pa | | | | | | | | | | |
| pf | | | | | | | | | | |
| cl2b | | | | | | | | | | |

Session record: date/time ____ light cold/warm ____ / ____ preset ____ blind order ____ GC16 method ____

## Fidelity of the 33^3 route (Mac numbers, `luts/MANIFEST.json`)

The device builds its 64^3 table from the 33^3 file by trilinear interpolation. Compared with the true 64^3 look (OKLab dE x100):
whole table mean 0.4-0.6, p95 about 1.5-1.9; patches (hues S=1/.5, skin, ColorChecker) mean 0.0-0.9, worst skin patch up to 3.7 (g4); the
whole-table max (19-26) sits on dark, strongly saturated cube-edge colors that the 33 lattice cannot resolve. Gray
axis: the stock-LUT tint of today/g4/g3 is kept (max 15 LSB vs 13). **g4n's exactly neutral gray axis is NOT kept:** 64-axis tint max 13 LSB,
mean 1.4 (true: 0). pa/pf/cl2b are 33^3 tables already, so they are shown exactly. g4/g3 keep what matters (red
ramp flat run 1, 64 distinct outputs; S=1 separation 5.1 vs 5.05); pastel C* drops (g4 6.7 -> 5.8, g4n 6.5 -> 5.7). Treat
pastels and dark saturated colors of g4/g4n as slightly off, and do not judge neutrality on g4n.

## Optional: photo capture

The existing rig (`work/design/color-baseline/calib_capture.py`, `eval_cal.py`; traps in
`research/phase-d/color-calib-2026-10-22/README.md`: locked camera, flare, registration) can photograph the card per look. Mention only; no new
rig is designed here. A photo per look is a record, not a replacement for the eye test.

## Not covered

- Fast / Extreme refresh modes (only Regal 180 is tested).
- Performance (the 33^3 route costs nothing extra at runtime; not measured).
- Per-app profiles (the cal prop is global).
- The 64-level banding question (the shim's 6-bit nearest-index quantization); showing it needs a shim change.
- Sunlight / other front-light mixes; long-term preference.
