# Module eink-compat 0.1.62 (vc63): scroll wait cut to 0 ms

Built 2026-12-08 on the host. Nothing installed, pushed or published; `work/rom/payload.json`, `work/rom/updates/` and `docs/` untouched.

## What changed and why

Production 0.1.61 + one hook, nothing else (diff: `hwcshim-0.1.61-wait.diff`).

The vendor HWC (`hwcomposer.mt6877.so`, firmware 4.9.0) commit thread (`OverlayEngine::threadLoop`) sleeps a fixed 120 ms (80 ms with a flag) after logging "skip,wait for next frame". The `usleep` call is at 0xa8658 (return address 0xa8660). While scrolling this wait, not the panel, set the frame cadence. The shim now hooks `usleep` in the vendor library's GOT and shortens that one call.

Measured during a drag: stock (wait 120) 165 ms per commit, 5.8 commits/s; wait 0: 36 ms per commit, 26 commits/s. Composer CPU rises from 0.92 to 1.87 cores during a drag. The end-of-scroll cleanup is unchanged. Owner's eye test on the panel: 0 > 20 > 40 > 120 (stock); he chose 0 ("significantly better").

## Knobs and defaults

- `vendor.debug.hwc.shim.scroll_wait_ms N`: -1 = off (pass-through). N >= 0: while `vendor.xrz.is_scrolling` is set, the wait becomes N ms (0 = no sleep). Runtime-changeable. **Module default: 0** (`post-fs-data.sh`, line after `pixel_interp 2`).
- `vendor.debug.hwc.shim.wait_ms N`: -1 (default, not set by the module) = off; N >= 0 cuts the wait in all states. `scroll_wait_ms` wins while scrolling.
- Values are clamped to 0..1000; the hook never sleeps longer than the vendor asked.

Safety: only exact requests of 120000 / 80000 us; only the thread named `OverlayEngine*`; when the vendor library BuildID is the known one, only the call site with return address 0xa8660. No locks, no allocation. Both knobs -1 = straight call to the real `usleep`. If the vendor library is a different build: the call-site check is skipped (the BuildID gate is off) and the cut applies to any 120000 / 80000 us `usleep` made by an `OverlayEngine*` thread via the GOT slot, so the effect is still limited to that thread and those values; the installer already refuses a different HWC build. If the GOT slot is not found, a warning is logged and the knobs do nothing.

## Artifacts

| Artifact | Path | sha256 |
|---|---|---|
| Release source | `work/shim/release/hwcshim-0.1.62.cpp` (= `hwcshim-0.1.61-wait.cpp`) | `e103e67d04fd0bc952c7bc8f36c223430c740bf48e92e05b59b48b941f416c08` |
| Shim, stripped | `work/shim/out/0.1.62/hwcomposer.mtk_common.stripped.so` | `4c853a1379c7b1e0af6863b4eac2563deb844d913da40fc5cd65877c20b92c81` (= `out/wait-only-20261208`) |
| Shim, unstripped | `work/shim/out/0.1.62/hwcomposer.mtk_common.so` | `d91198d9f40f3a1a0bffaccf0bb8b7249febe98ca3d5c02439f62c1706cd158b` |
| Module zip | `work/module/b1051c-eink-compat-v0.1.62.zip` (106,266 bytes) | `560dc1e38b9a36117812aeb6cf19d70679599e33c9187685397cbdc08beb5eef` |
| Rollback | `work/module/b1051c-eink-compat-v0.1.61.zip` | `9f178a324a1a75a4...eea319` (shim `8d58ce25...`) |

Zip vs 0.1.61: same 17 entries; only `module.prop` (version 0.1.62, versionCode 63; updateJson line unchanged), `post-fs-data.sh` (+3 lines: comment + `sp vendor.debug.hwc.shim.scroll_wait_ms 0`) and the shim `.so` differ. `work/module/b1051c-eink-compat/` mirrors the zip.

Checks: `check_no_lut.py` ok; DT_NEEDED same as production (liblog, libdl, libm, libc); host tests (`test_port_vs_golden`, `test_lutfile_goldens` 27/27, `test_colorv2_patch`) pass, run from a scratch copy of the harness against the release source (the original harness is untouched).

## Install / rollback

Same as 0.1.61: `magisk --install-module` the zip, reboot (no in-place shim swap). Quick off without rollback: `su -c 'setprop vendor.debug.hwc.shim.scroll_wait_ms -1'`. Rollback: install the 0.1.61 zip and reboot.

## Not done

- Not in `payload.json`, not published, updateJson not touched.
- No E-Ink Control toggle yet (the module default is the only switch; no pref persistence).
- Battery cost of long scrolling (about double composer CPU while dragging) not measured on the meter.
- The call-site check is specific to the known vendor BuildID.
- Clean install with this module not tested.
