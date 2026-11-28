# Text enhancement for the colour e-ink shim: prototype and recommendation (2026-11-28)

Host-side only, no device access. `hwcshim.cpp` was not edited. Everything lives in
`work/design/color-baseline/v2/textenh/` (below: `textenh/`).

## 1. What it does and clean-room status
Goal: crisper/darker text on the Kaleido 3 panel, like Bigme's `textEnhance` pass, without touching colour images.
From TEXT-ENHANCE-NOTES.md only the concepts were used: it is a neighbourhood filter (cannot be a LUT), it keys on
local edge strength plus "dark and neutral", and it darkens/thickens. The verbatim shader dumps were not opened and no
constants were taken from them.
Open-source reference with attribution: the `deepenText` / `neutralWeight` / `adjustPaper` SkSL in
dianqk/LineageOS_gsi_HBPC (Apache-2.0, lineage-23.2, commit c1b0751b, `hbpc/patches/hibreak/frameworks_native/0001-HiBreak-Pro-Color.patch`,
`EinkShader.h`). Candidate A takes its idea (neutral gate on pixel and neighbours, local luma range as edge measure,
darken by `Y - 0.75*low`-style term) but is an independent fixed-point implementation with different gate ramps, luma
weight ramp and gain. Keep the attribution comment in `textenh.c` when it enters the shim.

## 2. Candidates (all integer, `textenh_ref.py` is the reference)
Common: `Y = (54R+183G+19B+128)>>8`; `chroma = max-min`; neutral gate `g = clamp((56-chroma)*2, 0, 64)` (full below 24,
zero at 56); a neighbour counts for min/max only if chroma <= 24. Edge replicate. Output subtracts one `delta` from R,G,B
(neutral stays neutral), clamp 0..255. S = strength 0..100.
- A (3x3, R=1): `lo/hi` = gated min/max of Y over 3x3 (+ own Y); `e = clamp((hi-lo-20)*100>>7, 0, 64)`;
  `wl = clamp((230-Y)*13>>4, 0, 64)` (no darkening of paper-bright pixels, avoids halos on cream);
  `k = S*590>>8` (S=100 -> 0.9, twice the Apache amount; at 0.45 the effect was too faint);
  `a1=(e*g)>>6; a2=(a1*wl)>>6; m=(k*a2+32)>>6; delta=(m*(Y-(3*lo>>2))+128)>>8`. All uint16-safe (max 230*255).
- B (5x5, R=2): identical with a 5x5 window.
- C (unsharp, R=1): `blur=([1 2 1]x[1 2 1] of Y +8)>>4`; `d=((Y-blur)*k>>8)*g>>6`, k=S*2.56; `delta=-d` (signed, gated by centre only).
- D (thicken, R=1): `lo` = gated 3x3 min of Y; `dk = clamp((170-lo)*13>>4,0,64)`; `m=(((S*128/100*dk)>>6)*g)>>6`;
  `delta=((Y-lo)*m+128)>>8` (moves a pixel up to 50% toward the darkest neutral neighbour).

## 3. Order: before the colour table (decided by measurement)
The `today` table maps cream F7F4E7 to (255,240,167): chroma 88, and gray #666 to (98,98,107). After the table the
neutral gate sees yellow on every antialiased edge pixel and rejects it: test A-after-table gave almost no change
(`out/text_cream_sans8_order.png`, "AFTER table" tile equals "off"). So the filter must run on the source pixels,
before the table, where cream/white/gray are near-neutral (cream chroma 16). Side benefits: the table then maps the
darkened pixel consistently, and the filter can be fused with the lookup pass (see 6).

## 4. Test material (all generated, no project images)
`gen_pages.py` writes `textenh/pages/*.png` (2480x1860, 300 dpi scale): `text_cream`, `text_white` (Times, Georgia, Arial,
Rubik 400/500/300 at 8 to 16 pt, black/#666/#999, Hebrew in Rubik and Arial (visual order, digits reversed: test only),
Arial Narrow, UI buttons), `image` (synthetic colour art, a gray noise block, black-on-red and blue-on-cream captions,
a near-gray gradient strip), `comic` (6 panels, black outlines + colour fills, speech bubbles, thin lines).
Simulation `simulate.py`: page -> filter -> `golden/today.npy` via `pipeline.apply_table` -> FS16 (`audit/libfs16.dylib`).

## 5. Results (`out/`, all 1:1 unless named zoom)
Images: `<page>_<crop>_strength.png` (off / A S30,50,70), `<page>_<crop>_cands_S50.png` (off / A / B / C / D),
`text_cream_{sans8,serif12}_order.png`, `zoom4x_sans8.png`, `zoom8x_sans8_A.png`. Crops: serif12, sans8, gray, hebrew8,
thin, ui (text_cream); serif12, sans8 (text_white); edge, caption, gray (image); face, bubble (comic).
Tables: `out/metrics2.md` (ink mass change, bright/dark pixel fractions), `out/metrics.json`, `out/metrics_raw.txt`.
Ink mass = sum(255-Y) in a band around neutral dark text (stroke-weight proxy); after FS16 it matches pre-FS.

| page | A S30 | A S50 | A S70 | B S50 | C S50 | D S50 |
|---|---|---|---|---|---|---|
| text_cream ink mass | +3.1% | +5.2% | +7.1% | +5.7% | -1.4% | +10.5% |
| text_white ink mass | +3.4% | +5.8% | +8.0% | +6.3% | +1.4% | +14.6% |
| image page | +0.9% | +1.4% | +2.0% | +2.2% | -0.4% | +3.2% |
| comic page | +0.4% | +0.7% | +1.0% | +0.7% | +0.0% | +3.7% |
Pixels brightened by more than 3 Y: A 0.00 to 0.04% (none on white/comic), C 1.5 to 5.3% (halos), D 0.00 to 0.18%.
Pixels of the image page with chroma > 60 (the colour art): changed by 0 levels in every candidate and strength.

What I see (looked at the PNGs; differences are modest, a 300 dpi page is already sharp):
- A: strokes get slightly denser and edges firmer; the effect is clearest on thin Rubik (300 weight), small 8 pt Arial and
  gray #666 text at S50 to 70. No halo on cream (the luma ramp stops darkening of paper-bright pixels), no colour
  fringe, serifs keep their shape. At S30 it is hard to see by eye; S50 to 70 is visible. Not a dramatic change: honest
  expectation is "slightly bolder and cleaner", not Bigme-style heavy ink.
- B: nearly identical to A, a touch heavier; also touches 2 px away, so on the image page it darkens neutral texture
  more (+2.2% vs +1.4%, 3.2% vs 1.1% dark pixels). Not worth 36% more cost.
- C unsharp: bright overshoot halos around text (white outline visible on cream, 1.5 to 5% of pixels get brighter), and
  it lightens/darkens neutral image texture; chroma shift appears at edges. Rejected.
- D thicken: strongest darkening and visibly bolder, but blurry and with an olive/brown fringe on the cream (the
  darkened edge pixel goes through the yellowing table), the neighbour ring gets darker (ring dY -3 to -5), and thin
  lines in comics thicken. It is a useful "bold" option only for very thin fonts. Rejected as the default.
- Gating: colour fills, red caption background, comic fills and the colour art are untouched; black outlines and black text
  on colour fills are enhanced (they are neutral), the neighbouring colour pixels are never modified. A neutral gray noise
  block is modified slightly (A S50: max 13 Y change), a known limit: neutral photos/gray art behave like text edges.
- After FS16: no extra visible noise from A; 1.2% of pixels differ by more than 40 levels from the unfiltered FS16 output, concentrated on the text edge pixels themselves (D: 3.6%).
  Note FS16 error diffusion is chaotic: any small change makes the dither pattern differ far from the text (38% of
  far pixels differ on cream at S50, always at +-1 level steps of a texture that was already dither noise); this is
  not a visual artifact but means a re-filtered band redithers its rows (already true for any changed row).

## 6. Cost (single thread, 2480x1860, clang -O2, Apple silicon Mac, best of 15, S=50, hot caches)
Plain 64^3 uint32 lookup pass (same loop as the shim): 2.9 ms (0.63 ns/px). Scalar C, branch-light, row-ring structure:
| cand | ms (text page) | ns/px | x lookup | noise image ms |
|---|---|---|---|---|
| A 3x3 | 12.6 | 2.7 | 4.3 | 12.2 |
| B 5x5 | 16.4 | 3.6 | 5.6 | 17.1 |
| C unsharp | 4.9 | 1.05 | 1.7 | 7.8 |
| D thicken | 11.9 | 2.6 | 4.1 | 11.0 |
-O3 is the same within noise (no useful autovectorization of the prep stage). `textenh.c` is bit-exact with the numpy
reference (`test_exact.py`: pages + random noise, 4 candidates x 4 strengths, plus a banded call); the C version
splits into: prep per source row (deinterleave, Y, chroma gate, horizontal min/max with uint8), vertical min/max over
2R+1 rows (uint8, trivially NEON), per-pixel uint16 delta from planar rows, and a sparse apply (4 pixels skipped at
once when delta is 0; ~96% on text pages). NEON by hand should reach roughly 1 to 1.5 ns/px for A (estimate, untested).
Device estimate (not measured): the shim's lookup pass is memory/uncached-write bound (16.5 ms for the full frame on 4
threads = 37 MB moved at ~2.2 GB/s), and the Mac lookup is ~20x faster in thread time, so the Mac ratio does not
transfer. A scalar A is ALU work on L1-resident row buffers; assume the device core is 2 to 3x slower than the Mac:
about 6 to 8 ns/px scalar = 28 to 37 ms thread-time = +7 to 9 ms on 4 threads, or +2 to 3 ms with NEON; fused into the
lookup pass part of it hides behind the memory stalls. Planning number: +3 to 8 ms per full frame (+20% to +50% of
16.5 ms), roughly one third of that for a Fast-sized band (~620 rows): +1 to 3 ms. Must be measured on the device.
Extra rows per band: R = 1 for A (2 extra source rows read, 0 extra output rows if the rows are reprocessed only for
the band itself); see 7.

## 7. Recommendation
ONE candidate: A (3x3 neutral-gated local-contrast edge darkening), source-space, default strength 40 to 60
(per-app 0 to 100; 0 = bypass, zero cost). Reasons: halo-free and fringe-free, colour pixels untouched, only +4 to 5% ink
mass at S50 so it cannot wreck images, 3x3 means R=1, and it is the cheapest candidate with clean output (C is
cheaper but halos; B costs 30% more for no visible gain; D is bold and fringes). Mention in the UI/doc that it is
subtle on already-sharp 300 dpi text and strongest on thin, gray and small fonts; expose S up to 100 (A allows it).
Integration points in `hwcshim.cpp` (not patched):
1. New knob `vendor.debug.hwc.shim.text` 0..100 (per-app via the existing per-app table), read in `refresh_knobs`,
   part of the colour-params change detection so a change forces a full redraw (like other colour knobs).
2. In `color_apply_inc` (and its full-frame counterpart), per worker row range [r0,r1): replace the direct
   `T[q6..]` row lookup by: textenh prep/delta for rows r0..r1 reading source rows r0-1..r1 (R=1; clamp at 0/H-1), writing
   the filtered pixel to a small per-thread line buffer (L1), then the table lookup from that buffer into the rotating output
   buffer. The filter reads the source frame only; it never needs table output of neighbours, so threads are independent
   (each thread's bands overlap by 1 input row, read-only).
3. Changed-row logic: output row y depends on source rows y-1..y+1. If row y changed in the source, rows y-1 and y+1
   change too: extend each changed band by R=1 row at top and bottom before processing (merge touching bands). The
   rotating-buffer reuse for unchanged rows stays valid because the unchanged rows beyond the +-1 halo have identical inputs.
   Damage rects and the panel update region must include the extended rows (+-1 row, negligible area).
4. Modes: enable in the colour-table 16-level modes 177/180 and GC16 (where 16 levels per subpixel make the extra ink
   density visible); skip in Fast/Extreme (1-bit, thresholding wins), pen/ink-drawing damage and when colour pass is
   off or `text`=0. Order with HD256 `smooth`: filter first (inside the lookup pass), FS16 afterwards, unchanged.
5. Cost guard: skip the whole feature when the damage band is a full-screen video/scroll (is_scrolling) if the frame
   budget is tight; the filter is cheap on small bands, so only scrolling pages (full frames) are a concern. Measure with
   the shim's own per-frame timers: baseline 16.5 ms full frame, Fast 18 ms.
Next steps: NEON version of prep (ld4 deinterleave + vmax/vmin) and of the delta stage, device timing, then pick S
default per app (Reader apps 50 to 60, UI apps 0).

## 8. Files
`textenh/textenh_ref.py` (reference), `textenh/textenh.c` (C, `-DTEXTENH_MAIN` CLI and bench), `textenh/test_exact.py`,
`textenh/gen_pages.py`, `textenh/simulate.py`, `textenh/metrics2.py`, `textenh/make_bench.py`, `textenh/out/`, `textenh/pages/`.
Not done: real-device look (panel gamma/CFA effects on 1-px strokes are not simulated beyond the 16-level FS quantizer).
