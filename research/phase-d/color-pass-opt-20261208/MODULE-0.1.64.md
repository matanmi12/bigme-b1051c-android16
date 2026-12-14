# Module eink-compat 0.1.64 (vc65): faster color pass, identical output

Built 2026-12-08 on the host. Nothing installed, pushed or published; `work/rom/payload.json`, `work/rom/updates/` and `docs/` untouched; tablet not touched.

## What changed

Module 0.1.63 with the shim built from the bit-exact CPU optimisation source (`REPORT.md`, `opt.diff` here): faster Floyd-Steinberg smoothing (NEON, 4-row wavefront), soft force on mode flips (only changed or wrongly tagged rows are converted), dynamic 16-row chunks, equal-pixel skips in `conv_nearest` / tetra, in-place `scan_row`. Output, row stamps and counts are the same as 0.1.63. No new knobs, no GPU code, no lab `opt` knob, no perf-row instrumentation (`grep -c` on the source: `gpu` 3 (comments about SF's GPU rendering only), `gpush` 0, `shim.opt` 0). `post-fs-data.sh` unchanged (scroll_wait_ms 0, ct_snap 1). `module.prop`: version 0.1.64, versionCode 65, one sentence appended to the description; updateJson line unchanged.

The source has no version string or startup log line that names a version (0.1.63 did not add one either), so `hwcshim-0.1.64.cpp` is byte-identical to `hwcshim-0.1.64-wip.cpp`.

## Artifacts

| Artifact | Path | sha256 |
|---|---|---|
| Release source | `work/shim/release/hwcshim-0.1.64.cpp` (= `-wip`) | `78a0c21c08f072fc93ec4131f3e876a8b079cef6551de786471e296d02c6ba22` |
| Shim, stripped | `work/shim/out/0.1.64/hwcomposer.mtk_common.stripped.so` (474,960 bytes) | `1c688c205a33f8b2f62ec0171e9deaaeb8e3bcee3c976482ac64a66b8edd2b36` (= the `0.1.64-wip` stripped build and the one in the test zip `0.1.63-opt1`) |
| Shim, unstripped | `work/shim/out/0.1.64/hwcomposer.mtk_common.so` | `541c682fbf4f12dc240481662f2cb6231da2bf26846b3b2e0482a2dd599ba84f` |
| Module zip | `work/module/b1051c-eink-compat-v0.1.64.zip` (111,461 bytes) | `10de17dbbbdd87f69415ca54c51323a71735e55ac018e46606185c0e8a3001c5` |
| Rollback | `work/module/b1051c-eink-compat-v0.1.63.zip` | `1751b4567e3967e14926a6349856248cac9d8e3099f4c7f1d47adc23af8f1b25` (shim `960e7d00...`) |

Backups before the change: `backups/module.prop-eink-compat-0.1.63-20261208`, `backups/hwcomposer.mtk_common-0.1.63-20261208.so`.

Zip vs 0.1.63: same 17 entries in the same order and compression; only `module.prop` and the shim `.so` differ. `work/module/b1051c-eink-compat/` mirrors the zip.

## Build and checks

- `work/shim/build.sh` (NDK 26.3.11579264, clang++ aarch64-linux-android30, -O2 -g, strip with llvm-strip) run on a scratch copy of the shim dir with the release source as `hwcshim.cpp`, `OUT=work/shim/out/0.1.64`.
- `check_no_lut.py`: ok (build step, size and symbol checks); run again with the `lut/` windows on the stripped .so: 82 windows searched, none found. No stock-derived file in the zip.
- DT_NEEDED = liblog, libdl, libm, libc; HMI exported; `unzip -t` clean.
- Host bit-exactness harness (`host/bench164 equiv`, rebuilt from 0.1.63 vs the final source): 40 sequences, 1600 commits, 0 differences (earlier full runs in `host/fin_*.txt`: 300 sequences / 12000 commits and more, asan, tsan, mutation test).

## Device evidence (lab8 build, tablet, same boot, opt 1 vs 0; `research/phase-d/lab8-20261208/runs/20261208-075656/RESULTS.txt`)

Six alternating rounds, ct_snap 1, scroll_wait_ms 0. Color pass median (ms) opt 0 -> opt 1: drag 18.3 -> 10.4, short drags 18.6 -> 10.5, typing 21.5 -> 12.1, shade (0xb2) 21.8 -> 16.4; mode-flip commits (0xb4/0xb1) app switch 106.8 -> 85.7, shade 130.3 -> 95.9. Drag commit rate 25.8 -> 32.3 per s, short 23.7 -> 29.8; typing unchanged 7.5. Composer CPU about 1.95 -> 2.2 cores. Torn frames 0 of ~10900 fingerprinted commits in both arms; no ret=-1. The lab verdict marks the flip commits as a FAIL against the 70 ms goal (still 86-96 ms).

## Not tested

- This exact build (0.1.64, the release source built without lab code) has never run on the tablet; the device evidence is from the lab8 build with an `opt` knob. The release source has only the optimised paths, verified on the host only.
- Clean install of the zip untested; not in `payload.json`, not published.
- Composer CPU goes up a little (about +0.2 cores while scrolling); battery effect not measured.

## Install and verify

1. `adb push` the zip to `/data/local/tmp/`, `su -c 'magisk --install-module /data/local/tmp/b1051c-eink-compat-v0.1.64.zip'`, reboot (no in-place shim swap).
2. `su -c 'grep -E "^version" /data/adb/modules/b1051c-eink-compat/module.prop'` = 0.1.64 / 65.
3. `su -c 'sha256sum /vendor/lib64/hw/hwcomposer.mtk_common.so'` = `1c688c20...`.
4. ct_snap = 1, scroll_wait_ms = 0; with `perf 1` drag a list ~12 s: color pass about 10 ms. Set perf back to 0.

Rollback: install the 0.1.63 zip and reboot.
