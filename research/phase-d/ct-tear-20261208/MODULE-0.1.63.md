# Module eink-compat 0.1.63 (vc64): torn-frame fix (ct_snap), on by default

Built 2026-12-08 on the host. Nothing installed, pushed or published; `work/rom/payload.json`, `work/rom/updates/` and `docs/` untouched.

## The bug

While the screen changes fast (scrolling, shade), about 13 % of commits at the stock 120 ms wait and 2-4 % at wait 0 (0.1.62) put a torn frame on the panel: the upper part of one frame, the lower part of the next. The colour pass reads the SurfaceFlinger client target for its whole ~17-21 ms; SF re-renders the same buffer under it.

## Mechanism

SF's client-target queue has 3 buffers. The buffer of frame s is released after the present of frame s+1 and is dequeued again for frame s+3, which SF starts rendering right after frame s+2's present, before it hands s+3 over. So a read of frame s is only safe while the newest frame is at most s+1. At wait 0 the pass is long enough for the newest frame to reach s+2 on most commits (dist_end >= 2 on ~60 % of commits without the fix).

## The fix

`vendor.debug.hwc.shim.ct_snap` = 1 makes the colour pass two-phase.
1. Scan: one fast read of every client-target row into `g_craw` (the raw copy), changed rows marked. About 6-7 ms.
2. Validate against the client-target ring (now with the dma-buf inode of each entry). Safe iff newest_seq - picked_seq <= 1 and the picked buffer's inode did not re-appear in a newer entry. Otherwise re-pick the newest complete target and scan again, at most 2 rescans.
3. Convert the marked rows from `g_craw` (cached memory, the client target is no longer touched). Output, row stamps and copy-out are the same as the old pass.

The pick itself also skips a ring entry whose inode re-appeared in a newer entry. After 2 rescans without validation the pass goes on with what it read and counts it as `unvalidated`. With ct_snap 0 the code path is 0.1.62's (the ring only gained the inode, one `fstat` per setClientTarget).

## Device numbers (lab source, tablet, 2026-12-08, `runs/20261208-005602/RESULTS.txt`)

- Torn commits: 13 % (stock wait) and 2-4 % (wait 0) without the fix; 0 of 1111 fingerprinted commits with it; 0 unvalidated.
- About 12-14 % of commits rescanned once (1.12 scans per commit).
- Cost at wait 0: colour pass median 17.0 -> 18.5 ms (+1.5), commit gap median 37-39 ms, ~24 commits/s, composer CPU unchanged (~1.85 cores). Typing: 0 torn, 0 retries.
- 0.1.63 is a port of the fix into the clean 0.1.62 source (no instrumentation); the port itself is verified on the host only, not yet on the tablet.

## Knobs and defaults

- `vendor.debug.hwc.shim.ct_snap`: shim default 0; **module default 1** (`post-fs-data.sh`, after `scroll_wait_ms 0`). Runtime-changeable (read per commit): `su -c 'setprop vendor.debug.hwc.shim.ct_snap 0'` = the 0.1.62 pass.
- With `vendor.debug.hwc.shim.perf` >= 1 and ct_snap 1, each 60-commit summary is followed by `perf ctsnap passes=.. scans=.. retries=.. unvalidated=..` (lifetime counters since the composer started; scans include retries).
- Not ported from the lab source: the perf-row instrumentation, GPU shadow, `ct_fp` fingerprint logging, present-fence polling, the extended ctsnap lines.

## Artifacts

| Artifact | Path | sha256 |
|---|---|---|
| Release source | `work/shim/release/hwcshim-0.1.63.cpp` | `d1ca5b4ca4755b22ad4751514b107f53beeb04c7efcdc0cfecd12a6b7ddf4b16` |
| Shim, stripped | `work/shim/out/0.1.63/hwcomposer.mtk_common.stripped.so` | `960e7d001100a9197dfb03db913b2982fb35841512a6a4418e455eed4fac6620` |
| Shim, unstripped | `work/shim/out/0.1.63/hwcomposer.mtk_common.so` | `6568f67ec3eb1039289c55430007a75664628445ee63204075354f13b70dcad2` |
| Module zip | `work/module/b1051c-eink-compat-v0.1.63.zip` | `1751b4567e3967e14926a6349856248cac9d8e3099f4c7f1d47adc23af8f1b25` |
| Rollback | `work/module/b1051c-eink-compat-v0.1.62.zip` | `560dc1e38b9a36117812aeb6cf19d70679599e33c9187685397cbdc08beb5eef` (shim `4c853a13...`) |

Zip vs 0.1.62: same 17 entries; only `module.prop` (0.1.63 / 64; updateJson line unchanged), `post-fs-data.sh` (+2 lines: comment + `sp vendor.debug.hwc.shim.ct_snap 1`) and the shim `.so` differ. `work/module/b1051c-eink-compat/` mirrors the zip.

Checks: build with NDK 26.3 (`OUT=work/shim/out/0.1.63`, scratch copy of the shim dir); `check_no_lut.py` ok; DT_NEEDED = liblog, libdl, libm, libc (as production); host tests `test_port_vs_golden`, `test_lutfile_goldens` (27/27), `test_colorv2_patch` pass against the 0.1.63 source (scratch copy of the harness); ct_snap equivalence test (`snap_test_clean.cpp`, 42 cases x 8 frames: text 0/40, tetra, nt 1/4/8, smoothing; one-phase vs two-phase vs two-phase after 1 or 2 torn scans) byte-identical craw / cproc / commit buffer, row stamps and counts identical in the single-scan case.

## Not done

- Not installed on the tablet, not in `payload.json`, not published.
- The 0.1.63 build itself has not run on the tablet; only the lab source did.
- The fingerprint that measured "0 torn" sampled only 48 rows per window, so a tear confined to other rows would not have been seen.
- The safety rule assumes a 3-buffer queue. The distance limit is 1 only while the ring shows >= 3 distinct buffers (inodes); with fewer (2-buffer queue: s+2 reuses the buffer) the limit drops to 0, so almost every pass is "unvalidated" or rescanned, costing time (up to 2 extra scans, each possibly waiting for a newer target) but never giving a wrong accept. Also a pass with no ring pick (peek / handle sources) is not validated.
- No E-Ink Control toggle.

## Install and verify (morning)

1. `adb push work/module/b1051c-eink-compat-v0.1.63.zip /data/local/tmp/` then `su -c 'magisk --install-module /data/local/tmp/b1051c-eink-compat-v0.1.63.zip'` and reboot (no in-place shim swap).
2. `su -c 'grep -E "^version" /data/adb/modules/b1051c-eink-compat/module.prop'` = 0.1.63 / 64.
3. `su -c 'sha256sum /data/adb/modules/b1051c-eink-compat/system/vendor/lib64/hw/hwcomposer.mtk_common.so /vendor/lib64/hw/hwcomposer.mtk_common.so'` = `960e7d00...`.
4. `su -c 'getprop vendor.debug.hwc.shim.ct_snap'` = 1; `su -c 'getprop vendor.debug.hwc.shim.scroll_wait_ms'` = 0.
5. `su -c 'setprop vendor.debug.hwc.shim.perf 1'`, drag a long list for ~12 s, `adb logcat -d | grep -E "perf n=60|perf ctsnap"`: commit gaps ~35-40 ms, `perf ctsnap` retries about 10-14 % of passes, `unvalidated` 0 or near 0. Set perf back to 0 afterwards.

Rollback: install the 0.1.62 zip and reboot. Quick off: `setprop vendor.debug.hwc.shim.ct_snap 0`.
