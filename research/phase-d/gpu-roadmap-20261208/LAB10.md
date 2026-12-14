# lab10 (2026-12-08): CFA-aware mask dither on the CPU (`smooth 2`) and on the GPU (`gpu_post 2`), GPU live for Regal / HD

Nothing here has run on the tablet. Everything below "Host verification" ran on the Mac only.
Source: `work/shim/lab10/hwcshim.cpp` = lab9 + the changes below (`shim-lab10.diff` in this directory is the diff against `work/shim/lab9/hwcshim.cpp`).
Build: `work/shim/lab10/build.sh` -> `work/shim/out/lab10/` (arm64, NDK 26.3, no warnings, `check_no_lut.py` ok, 863,184 B unstripped < 1,000,000, stripped 291,336 B).
Test zip: `work/module/test/b1051c-eink-compat-v0.1.61-lab10.zip` (module.prop 0.1.61-lab10, versionCode 64; the lab9 module tree with the lab10 stripped shim; `post-fs-data.sh` unchanged except one comment: it still sets `scroll_wait_ms 0`, `ct_snap 1`, `opt 1`, still has the production `smooth 1`, and never sets a gpu knob).

## 1. What changed

### CPU: `smooth 2` (mask dither instead of Floyd-Steinberg)
- Same modes (177, 180 only, `smooth_mode`), same place in the pipeline (after the table conversion into `g_cproc`, before the copy into the commit buffer), same output level set. FS (`smooth_strip`, `q16`) quantises to `((v*240+2160)>>12)*17` = 17*k, k = 0..15 and copies the alpha byte; the mask rule gives 17*(b+up), b <= 15 (r = 0 at v = 255, so b + up <= 15) and also copies alpha. The rule of the dither report matches the shim's level set exactly; nothing had to be adapted.
- Rule per channel, ONE mask value m for R, G, B: `b = v/17, r = v - 17 b, up = 512 r > 17 (2 m + 1), out = 17 (b + up)`. The NEON code uses the equivalent `r > thr[m]`, `thr[m] = (17 (2 m + 1)) >> 9` (checked for all 65,536 (v, m) pairs against the integer rule and the float definition), `v/17 = (v*241)>>12` (checked 0..255).
- Mask: `work/shim/lab10/bn255cfa_a4.r8` (copy of `dither/masks/bn255cfa_a4.r8`, 65,025 B, sha256 62810892...c125) -> `dither_mask255.h` (`gen_mask_header.py`, generated at build time of the repo, sha256 recorded in the header) as `static const uint8_t kMask255[255*255]`; indexed by the commit buffer's pixel `(y % 255, x % 255)`, never `& 255`. The grain is tied to the screen, not to the content.
- Implementation: `dither_row` (NEON, 16 pixels per iteration, 8-bit arithmetic only: `vmull_u8` for v/17, `vcgtq_u8` against the replicated threshold, `vbslq_u8` keeps the alpha byte; scalar `dither_row_scalar` for `opt 0` and as the reference). `DitherJob` / `dither_rows_job` run on the existing worker pool with the same dynamic 16-row chunks as `copy_rows_job` and dither exactly the rows `g_crowseq[y] > k.synced` (the rows copy_rows_job would copy) straight from `g_cproc` into the commit buffer. No `g_csm` / `g_csm_in` (2 x 18.4 MB) are allocated or touched for kind 2, no strips, no error carry.
- `smooth_mode()` now returns the kind (0/1/2); `color_apply_inc(..., int smooth, ...)`; `g_csm_last` is an int kind. `smooth` values > 2 keep the lab9 meaning (1).
- Mode-flip review. FS-only work removed for kind 2: the `g_csm_valid` reuse cache, the `top = 0 .. bot = height` whole-frame FS pass after a flip, the two big reallocs. What remains on a flip (178 -> 180, 1 <-> 2, 0 <-> 2) is the existing force: every row is restamped (soft: no conversion, `g_cproc` is still valid) because the three rotating commit buffers hold rows of the other kind; each buffer then receives one full-frame dither the next time it is used. That cost cannot be avoided (the whole buffer changes), it is one dither pass (about 1 ms on the Mac at 4 threads, see section 4), and the smooth 1 behaviour is untouched (host equivalence below).

### GPU: `gpu_post 2` (the same dither fused into the table lookup, one pass)
- New programs 8..12 = table variants 0..4 with the dither fused: `build_prog` assembles head (with `out vec4 o;` turned into a global `vec4 o;`) + `FS_DITHER_DECL` + the variant body (`main` renamed `body_main`) + `FS_DITHER_MAIN`. The fused code reads `o` as the 8-bit value the render target would have stored (`clamp(o,0,1)*255+0.5`), applies the same integer rule with `m = texelFetch(mask, ivec2(uvec2(ivec2(gl_FragCoord.xy)) % 255u), 0).r` and writes `17 k / 255` (round-trips exactly through RGBA8; checked in float32).
- Mask texture: R8UI 255x255 on texture unit 3, NEAREST, uploaded once by the first fused job (`Job.upload_mask`, unpack alignment 1 for the 255-byte rows), sampler `mask` bound to unit 3.
- Orientation: the live output buffer is an FBO over a texture of an AHardwareBuffer; row 0 of the texture is memory row 0, `gl_FragCoord.y` is the texture row, and the lookup already reads the client target with `texelFetch(src, ivec2(gl_FragCoord.xy))` (no flip anywhere in the existing pass). So `ivec2(gl_FragCoord.xy)` IS the commit-buffer pixel the CPU uses; `uFlipY` of the report's stand-alone shader is not needed and not used. The mask is anchored to the same pixel on both sides.
- Works with `gpu_snap` 0 and 1 (the dither rides on the colour pass, which reads the snapshot with snap 1), with every `gpu_var` 0..4 (var 0 is bit-exact against the CPU). `gpu_post 1` (Bayer placeholder, two passes) is unchanged.

### GPU live for Regal / HD
- `lv_block`: `smooth 1` and `text > 0` still exclude live (reason `smooth/text`); `smooth 2` qualifies only when `gpu_post == 2` (and, through the existing mode check, only with `gpu_modes 1` for 177 / 180); `smooth 0` commits behave as in lab9.
- A live frame is dithered iff the commit's smooth kind is 2 (`lv_frame(..., dith)`); 178 / 179 frames with `gpu_post 2` get no dither (the CPU gives none there either). `mod.dither` is set to 0 for a dithered live commit, as the CPU path does for every smoothed commit. The kernel-reject redo path now passes the commit's `smooth` kind (it passed `false` before, which was right while only 178 / 179 could be live).
- Checks: the arming self-test is unchanged (nearest, 178-style). The first smooth-2 commit that qualifies (state armed or not) is sent through the CPU path and followed by `lv_selftest_dither`: variant 0 with the fused dither into the NEXT output buffer (`g_lo_next`, never the one the kernel may still read), 64 rows read back and compared bit for bit with `conv_lookup` (nearest) + `dither_row_scalar` of the same row; counts only if the client target validated. Pass -> `g_lv_dither_ok`, Regal / HD commits go live. Mismatch -> `g_lv_dither_dead` (dithered commits stay on the CPU, live for 178 / 179 continues) and an error line with the first differing pixel (not `lv_dead`).
- `verify`: the first `gpu_verify` (default 8) live DITHERED frames are read back and judged separately (`verify(dither)`, own counter `g_lv_verified_d`; var 0 must be exact, other variants use the lab9 mean-difference limits against the CPU tetra reference dithered with the same mask). A failure sets `g_lv_dither_dead`.
- Perf logging: `perf1` (CPU commits) gains `sm=<kind> sm_us=<wall us of the smoothing / dither stage including its copy-out into the commit buffer>` (separate from `ts_conv_us`, the thread-summed conversion time, and `ts_scan_us`); the `perf n=60` window gains `smooth_us=mean/max(over N smoothed commits)`. `perf1-live` shows `post=<gpu_post> dith=<0|1 for this frame>`.

## 2. Knobs (`vendor.debug.hwc.shim.*`; defaults = lab9 behaviour)

| knob | values | default | lab10 meaning |
|---|---|---|---|
| `smooth` | 0 / 1 / 2 (>2 = 1) | module sets 1 (production); shim default 0 | 2 = mask dither in 177 / 180, stateless, same level set as 1 |
| `gpu_post` | 0 / 1 / 2 | 0 | 2 = mask dither fused into the lookup (live frames of smooth-2 commits only); 1 = Bayer placeholder as in lab9 |
| `gpu_modes` | 0 / 1 | 0 | 1 lets 177 / 180 go live (smooth 0, or smooth 2 together with gpu_post 2); text > 0 and smooth 1 still excluded |
| `gpu`, `gpu_var`, `gpu_snap`, `gpu_fence`, `gpu_verify`, `pace_ms`, `fcp_skip`, ... | as lab9 | as lab9 | unchanged |

With `smooth` 0/1 and `gpu_post` 0/1 nothing differs from lab9 (section 3).

## 3. Consistency findings (item 4), all read from the source

- Scroll commits (0xb2 = 178, 0xb3 = 179): `smooth_mode` is true only for 177 / 180, so they get NO shim dither with smooth 1 today (the kernel dithers there: vendor dither 3 / 6, or `fast_dither`) and none with smooth 2. Confirmed; unchanged. The scroll-end commit that goes out in the app's mode 177 / 180 (scroll_clean 2 / the vendor's cleaning GC16 rewritten to the app's mode) is smoothed like any 177 / 180 commit.
- `smooth` is decided from the commit's mode at the top of the hook: a vendor GC16 commit (mode 4) is NOT smoothed (dither field from the vendor / `gc16_prep`). The settled full-refresh helper (`recommit`, gc16_req / auto N / wake) uses `smooth_mode(stage_mode)` with the app's last vendor mode, so there the frame IS smoothed (smooth 1 and, now, 2) and goes out as mode 4. smooth 2 inherits exactly this; the asymmetry already exists for FS.
- `gc16_prep`: only edits the `dither` field of a re-sent commit after a Fast / Extreme / A2 update (`fast_last`); smoothed frames carry `dither 0` already. No interaction with the smooth stage; unchanged.
- Standby (sleep) frame: the app's raw RGBX frame is committed as it is (no colour pass, no smoothing, `standby_dither` field); smooth 2 does not touch it.
- Pen ink commits: `color_apply` (box pass, no smoothing, Fast / pen modes): untouched.
- Navigation strip / IME sub-rect commits: `smooth` is computed from the app's mode BEFORE the rewrite to `nav_mode` / `ime_mode`; the colour pass is the full frame, the rect commit cuts a rectangle out of the already dithered commit buffer with `dither 0`. The mask is addressed by absolute buffer pixel, so the grain inside the strip is the grain of the full frame (no phase shift at the rect edge).
- GPU live of such a frame: nav / IME splits are excluded from live (`LR_SPLIT`) as in lab9.
- The path after a GPU live frame (forced full CPU pass, caches stale) produces the same dithered frame as the GPU (var 0) because the CPU is stateless: no FS "keep the last output of an unchanged input" cache is needed or lost.

## 4. Host verification (Mac, `work/shim/lab10/host/`)

Harness: `host/build.sh` extracts the colour block (`extract2.py`) from lab9 (`orig`) and lab10 (`opt`) and builds the 0.1.64 harness (`bench_l10`) and `dcheck`. The old harness stubs were extended for the lab8/9 perf and snapshot state that now lives above the block (`host/ns_body.inc`, comment "lab10").
- Knobs off = lab9: `bench_l10 equiv 300 40 100000` -> `equiv OK: 300 sequences, 12000 commits compared`; `equiv 30 250 200000` -> `equiv OK: 30 sequences, 7500 commits`. 19,500 commits, random smooth 0/1, text, pixel_interp 0..2, ct_snap, retry scripts, 1..8 threads, all modes; every commit compares the commit buffers, `g_craw`, `g_cproc`, `g_csm`, `g_csm_in`, row stamps / tags and all scalar state byte for byte between lab9 and lab10: identical. (Not re-run: ASan/TSan of the 0.1.64 work; the changed pass was run under ASan+UBSan for the row function only, below.)
- smooth 2 vs the Python reference: `python3.14 work/shim/lab10/host_dither_check.py` (output saved in `host/check_result.txt`). 101 commits through the real `color_apply_inc` block: full-page changes, identical commits (0 rows; the three commit buffers rotate), typing band, scroll, shade, first / last row, rows 254/255/509 (mask wrap), modes 178 -> 180 -> 178 -> 177 -> 178 -> 180 -> 4 -> 180 with partial updates in between, kind flips 2 -> 1 -> 2 -> 0 -> 2, and 6 random sequences (random threads 1..8, ct_snap, pixel_interp 0..2, modes 177/178/179/180/4, random kind flips). After every commit the WHOLE 2480x1860 commit buffer was compared with the reference: kind 2 (54 commits) == `ref(g_cproc)` exactly, kind 0 (35 commits: 178 / 179 / 4 / smooth 0) == `g_cproc` exactly (no dither), kind 1 (12 commits) only checked for the 16-level value set. Result: 0 of 101 FAILED, 4,612,800 pixels compared per kind-0/2 commit. The numpy reference was itself cross-checked against `dither/cands.py` `mask_quant` on a 60x300 crop (identical), the r8 file is identical to the report's, and the integer rule == float rule for all 65,536 (v, m).
- NEON row vs scalar: `host/dcheck rowtest`: 69,870 rows, 0 mismatches (all 256 values x every mask row x 2480 px, random rows of widths 2480 / 2560 / 2477 / 255 / 256 / 100 / 17 / 16 / 1, y = 0..509), also clean under ASan+UBSan.
- Shaders: `check_shaders.py` runs glslangValidator on the vertex shader, the 7 lab9 fragment bodies and the 5 fused variants exactly as `build_prog` assembles them: 13 checked, 0 failed. Source-level assembly buffers (head 417 B of 640, body <= 518 B of 2400) checked.

NOT covered by any host run: the fused shader on the Mali driver (glslang checks syntax only), the R8UI texture upload, `texelFetch` on an integer texture, the self-test / verify code paths (they compile, they follow the lab9 pattern, they have never executed).

## 5. Mac timings and device estimates

Mac (Apple Silicon, `dcheck time`, median of 5 reps x 8 commits, `ct_snap 1`, pixel_interp 0): "smooth stage" = FS pass + copy-out (smooth 1) or the dither pass (smooth 2).

| scenario (mode 180) | threads | total smooth 1 | total smooth 2 | smooth stage 1 | smooth stage 2 |
|---|---|---|---|---|---|
| full frame (app switch) | 1 | 13.38 ms | 3.22 ms | 11.25 | 1.15 |
| full frame (app switch) | 4 | 3.92 ms | 1.06 ms | 3.17 | 0.36 |
| shade (1100 rows) | 4 | 2.47 | 0.76 | 1.93 | 0.24 |
| scroll (600 rows) | 4 | 1.47 | 0.51 | 1.08 | 0.13 |
| typing (40 rows) | 4 | 0.41 | 0.32 | 0.10 | 0.02 |

ESTIMATE for the tablet (Mac x 17.6, the known ratio; the real ratio of a memory-bound NEON loop on the A55/A76 cluster may differ, treat as +-40 %):
- smooth stage, full frame, 4 threads: FS 56 ms -> dither about 6 ms (device observation for FS: about 72 ms, so the ratio for FS looks closer to 22; the same factor would give about 8 ms for the dither). 1 thread: FS 198 ms -> dither 20 ms.
- whole colour pass of a full-frame Regal / HD commit (scan + convert + stage), 4 threads: 69 ms -> 19 ms on the 17.6 scale. Of the 86-96 ms Regal / HD full-frame commit seen on the device, 60-72 ms disappear: expect about 25-40 ms (ioctl and prep unchanged).
- shade: 43 ms -> 13 ms of colour pass; typing 7 -> 6 ms.
- GPU live (lab8 numbers, GPU at 385 MHz): lookup 11.4 ms; the fused dither adds ALU for 3 channels and one 1-byte texel fetch per pixel: guess +1 to 3 ms. So live Regal / HD would be about 13-15 ms of GPU draw against about 19 ms (estimate) of CPU colour pass with smooth 2: a small time gain, the real gain is CPU / battery (the composer's colour threads idle). That is what the device test must measure.

## 6. Open risks

1. Never run on the device: the first `gpu 2` + `gpu_post 2` may fault in the driver (integer texture, new program). Same staged arming as lab9; the module never sets a gpu knob.
2. CFA alignment: the mask period 255 = 3x85 assumes the panel's colour-filter lattice is aligned with the commit buffer's (x, y). The CPU and GPU paths share that anchor, so they agree with each other either way, but the look (grain colour cast) decides whether the anchor is right. If the owner sees a coloured grain on grey, the phase (x or y offset by 1 or 2) is the first thing to try: not built as a knob.
3. Mean-limit judging for `gpu_var` 1..4 with dither (verify(dither) compares against the dithered CPU tetra): rare level flips near the threshold are expected and are inside the limits; if a limit trips, only the dither goes off (`g_lv_dither_dead`), not live.
4. The first Regal / HD commit after arming goes through the CPU and the dither self-test runs after its ioctl (a one-time ~30-60 ms job on the commit thread, like the arming self-tests).
5. The mask dither has no error diffusion: gradients show a fixed blue-noise grain where FS shows worm-like structure; the report's metrics favour it on the CFA model and disfavour it on the RGB model (FS 0.365 vs 0.54). Only the owner's eyes decide.
6. `smooth 2` + `text > 0` works on the CPU (dither after text), never live.
7. The Mac:tablet ratio is an assumption (section 5).

## 7. Where the source contradicted the brief

- "extract-and-diff as the lab9 agent did" is not usable as proof any more: the colour block is deliberately different in lab10. The old host harness could not even compile lab9's block (perf / ct_snap state declared above the block); stubs were added in `host/ns_body.inc`, then the full equivalence run was done lab9 vs lab10 (section 4).
- `gpu_post 2` is built only as the fused single pass; the two-stage Bayer path stays `gpu_post 1`. The two-stage path for the dither was not built (fusing did not complicate the variants).
- The arming self-test cannot cover the dither (it draws nearest without post and arms on commits of any qualifying mode); a separate one-time dither self-test was added instead of changing the arming counts.
- `lv_compare` / `try_compare` (shadow mode `gpu 1`) still refuse any smoothing: the shadow compare was not extended (item 3 asked for the self-test / verify compare, which is covered).
- The redo path after a kernel refusal passed `smooth = false`; it now passes the commit's kind.
