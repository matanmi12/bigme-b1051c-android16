# Device log 2026-12-09 (afternoon): eink-compat 0.1.66-rc1 + E-Ink Control 0.16.5

Owner's OK: "יאללה רוץ" (install of the test zip + app, one reboot). No partition writes.
Raw material: `research/phase-d/gpu-roadmap-20261208/runs/20261209-144231-rc1-install/`
(preflight.txt, module-install.txt, post-boot.txt, end-state.txt, props-*.txt, prefs-after/, shots/).

## What was installed (14:42-14:52)

| Item | File | sha256 |
|---|---|---|
| Magisk module eink-compat 0.1.66-rc1 (versionCode 67, test zip, no updateJson) | `work/module/test/b1051c-eink-compat-v0.1.66-rc1.zip` | 2522f13e…a61ce8 |
| shim inside it (lab11 = lab10 + blue gamut fix) | `work/shim/out/lab11/hwcomposer.mtk_common.stripped.so` | f4242421…277ec9 |
| einkd inside it (pen scroll, per-input scroll modes, GPU clock boost, composer guard) | `work/einkd/lab-scrollmodes/einkd-scrollmodes` | def791db…0d5864 |
| E-Ink Control 0.16.5 (versionCode 84) over 0.16.3 | `work/app/einkctl-0.16.5.apk` | 619433b1…47340b |

Install path: `magisk --install-module`, one reboot (shim rule: never in place). The app with `adb install -r`.

Backups before the install: app prefs in `/data/adb/b1051c/backup-einkctl-20261209-1442/` and
`backups/einkctl-prefs-20261209-1442/`; the old einkd in `/data/adb/b1051c/einkd.orig-d7a7bc91`.
Rollback module: `work/module/test/b1051c-eink-compat-v0.1.61-lab10.zip`.

## Verified after the reboot

- Module 0.1.66-rc1 active; shim and einkd shas on the device match the table.
- Shim log: color tables line shows `gamut_scan=1`; 0 warnings, 0 errors; no crash. Composer pid 1389, stable to the end.
- Settings migration: 5 per-app rows kept; the old user preset "KOReader" became custom id `u1`; `preset_store` JSON v1.
- The app wrote `vendor.debug.b1051c.scroll_finger` 178, `scroll_pen` 178, `vendor.debug.hwc.shim.scroll` 178, `shim.gpu` 0.
- Clean mode: einkd sets `vendor.debug.hwc.shim.wait_ms` 0 during the drag and -1 at the end; panel stays in 0xb4.
- GPU clock boost: einkd can write `/sys/kernel/ged/hal/custom_boost_gpu_freq` (index 20 about 0.4 s after touch-down, back to 37 about 2 s after the session); no avc denial for einkd.
- GPU live set by hand (props): armed `var=2 (asked 2)`, left cleanly.
- End state: GPU off, clock index 37 (385 MHz), stay_on 0, home screen, einkd pid 3310.

## Not verified / open

- Clean scroll rate: the injected slow drag `gs_vslow` gives about 2 updates/s in any mode, so the automated check says nothing. Needs a hand drag or `gs_drag15`.
- Pen modes by hand, blue ramp by eye, boot re-apply of GPU ON, crash guard (must never be tested by killing the composer).
- Non-fatal SELinux denials from the `hwcshim-gpu` thread at arming.
- `vendor.xrz.global_refresh_mode` read 178 in preflight and 180 at the end: probably the foreground app's profile, not ruled out as a migration effect.
- `scroll_clean` reads 1 although the module sets 2: the app's "Scroll refresh = Full" pref overrides it (explained, not a fault).
- Layout: Motion tab had the "GPU rendering" chip below the fold and the per-app editor's left column too long: fixed in 0.16.6 (next entry).

## Follow-up the same day: E-Ink Control 0.16.6 (layout only)

Built `work/app/einkctl-0.16.6.apk` (versionCode 85, sha256 a29736be…2044af, same signer). View order and one note string only:
Motion tab right column gets Video + a "Rendering" section with the GPU chip; per-app editor moves the two scroll rows to the right column;
note text "about 25 to 30 screen updates per second instead of 6 in Fast and Extreme". 
Installed 14:53-15:00 with `adb install -r` (no reboot); run dir `research/phase-d/gpu-roadmap-20261208/runs/20261209-145339-einkctl-0166/`.

- Prefs identical to the backup after first launch (later only `ui_tab` and a new `gpu_live=false`); `preset_store` v1 with `u1`; 5 per-app rows; KeeperService + AppProfileService running; no crash.
- Screenshots 01-13 checked: the "Rendering" header + GPU chip + note fully visible; per-app editor fully reachable. One cosmetic flaw: the sample lines in the color preset editor preview clip their last character on the right.
- GPU chip ON (tap 14:56:10.8): `gpu` 2, `gpu_var` 2, `gpu_post` 2, `gpu_modes` 1, `gpu_verify` 8, `gpu_snap` 0, `persist.b1051c.gpu_boost` 20 within 1.5 s. Shim: selftest var=0 diff 0; variant-check var=2 vs tetra max=0. `ARMED after 3 validated self-tests (5 tries, 2 inconclusive)` at 14:57:00.360, about 49 s after the tap (mostly static screen; measured once). `perf live n=60: gpu-live 49/60, draw_us p50=8286`.
- Clock boost: `input swipe` does not trigger it (not a kernel touch event). Raw tap on `/dev/input/event5`: down 14:58:00.648, node 20 at .720, `einkd: gpu: restored 37` at 14:58:02.890.
- GPU chip OFF (tap 14:58:23.8): `gpu` 0, `gpu_boost` -1, node 37, `gpu live: left (gpu=0)` at 14:58:24.738. Composer pid 1389 throughout. 0 `avc: denied`, no FATAL.
- Vendor PowerHAL logs `write file (/proc/gpufreq/gpufreq_opp_freq,955000) fail` on every touch, GPU on or off: from system_server's touch hint, not from the shim.
- End state: GPU off, node 37, scroll_finger/pen 178, einkd pid 3310, stay_on 0, launcher.
- Not verified: chip state on screen after OFF (prefs + props say off), clock boost with a real finger, arming time more than once.
