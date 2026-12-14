# Wi-Fi `[CONN_BUS_C]ahb_apb_timeout` on Bigme B1051C Pro: findings (phase 1, read-only)

Date 2026-12-06. Nothing was changed on the device. Files: `dev/` (modules pulled from /vendor/lib/modules, `devinfo.txt`, `dmesg_full.txt`), `thirdparty/` (downloaded public sources, never executed).

## 1. Chip, driver, firmware
- SoC MT6877 (Dimensity 900), kernel 4.19.191 (built 2026-03-18), vendor modules in /vendor/lib/modules (no vendor_dlkm).
- Connectivity: connsys "soc5_0" (CONNAC2x), A-die MT6635 (`vendor.connsys.adie.chipid=0x6635`), conninfra HW version id 0x02060002.
- Loaded modules: `conninfra`, `wlan_drv_gen4m` (2.7 MB, driver version 1_0_1), `wmt_chrdev_wifi`, `connfem`, `bt_drv_6877`, `gps_drv`, `fmradio_drv_connac2x`.
- Wi-Fi firmware: `t-neptune-main-soc5_0-2038-MONTROSE_SISO_SOC5_0_E1_MT6635_ASIC-20230913133902` (props `vendor.wlan.firmware.version`). RAM code `/vendor/firmware/WIFI_RAM_CODE_soc5_0_1c_1.bin`, patches `soc5_0_ram_*_hdr.bin`.
- Config files: `/vendor/firmware/wifi.cfg` (109 bytes: Nss 1, NssRx 1, SpeIdxCtrl 0, SGCfg 0, ForceDbdcScanCtrl 1, DbdcScanCtrl 1, DbdcMode 0, ForceTxStream 1), `/vendor/firmware/conninfra.cfg` (`co_clock_flag=1`). No wifi_fw.cfg.
- The string `ahb_apb_timeout` / `CONN_BUS_*` lives only in `conninfra.ko` (function `consys_bus_hang_dump_c`, called via `conninfra_is_bus_hang`). No module parameters exist (conninfra only has gConnInfraMajor; wlan_drv_gen4m none).

## 2. What the message is
Source (same SoC, public): xiaomi-mediatek-devs/android_kernel_xiaomi_mt6877 (branch lineage-21), copies in `thirdparty/xiaomi_mt6877/` and `thirdparty/xiaomi_gen4m/`. Function strings in the device .ko match this source exactly.
- `consys_is_bus_hang()` (conninfra, mt6877_consys_reg.c) is a bus-health probe. It always runs `dump_a/b/c`, which print CONN_BUS_A/B/C lines (power, clock, sleep-protect, `ahb_apb_timeout`, `debug_ctrl_setting`, axi layer...). `ahb_apb_timeout` is just the 7 registers of "ahb_apb_timeout_dump" (0x1806_0414/0418/042C/0430/041C/0420 and 0x1806_0410: bus off/on dbg regs and the timeout log). The text is "dump of the timeout-debug registers", not "a timeout occurred".
- Actual error conditions are separate messages at error level: `conninfra off bus might hang irq_b=...`, `conninfra off clock fail`, "conn_infra off domain bus timeout irq", slp_prot errors, "Chip reset". None appear in dmesg (grep: 0).
- Healthy evidence in our dump: CONN_BUS_B irq_b=0x1 (the "healthy" value), clock detect 0x6 (both clocks present), ip version 0x02060002 (expected), `slp_prot` and timeout-log fields 0. Registers in field 1/3 (0x18001004, 0x18004058) look like address-capture registers; with the log field (7th) = 0 they are leftovers, not a fresh timeout. Confidence: medium-high that it is not a fault; medium on exact register semantics (no public register map).
- Level: the strings carry `<6>` (KERN_INFO). In MediaTek's source they are `pr_debug`; this build turned them into always-on info. So no dynamic-debug or console-loglevel control exists for them.

## 3. Why it prints (trigger found)
- Chain: `halSetDriverOwn()` (hal_pdma.c) -> `asicConnac2xWfdmaReInit()` (cmm_asic_connac2x.c, line ~368) -> comment "for bus hang debug purpose" -> unconditional `chip_info->checkbushang()` = `soc5_0_CheckBusHang()` -> `conninfra_is_bus_hang()` -> full CONN_BUS dump. This runs on every transition from FW-own (chip deep sleep) to driver-own, in `hif_thread`, explaining why only that thread prints.
- Device log confirms the order: `CONN_BUS_B/C ... ahb_apb_timeout` immediately followed by `halSetDriverOwn: DRIVER OWN Done[1.6 ms]`, then `halSetFWOwn: FW OWN:1` about 25 ms later. Dump spacing histogram (155 dumps): mode 0.1 s (89), 0.0-0.1 s (40), 0.2 s (15). ~100 ms matches the AP beacon interval (power-save wake every beacon, DTIM 1) plus ARP/broadcast from the LAN (`statsParseARPInfo` lines in the same window).
- Screen on/off: with screen off the framework puts the driver in suspend-mode optimization (longer DTIM / no per-beacon wake; hif_thread asleep, 0 dumps). With screen on, power save wakes the chip each beacon, so each wake dumps. During heavy download the chip stays driver-own (fewer FW-own to driver-own transitions), hence 50/min instead of 155. This is inference from code and our counts (medium confidence); phase 2 tests it.
- Other possible dump callers (not the idle cause): perf monitor timer (1000 ms, `PerfMonPeriod`, sets tx-hang check; dump only if tx hang), `wlanAdapterStart`, `halDumpHifDebugLog`. They are not seen in idle logs.
- Cost: ~14 log lines per dump, ~155 dumps/min = ~2100 lines/min; hif_thread 0.74 s/min, logd ~1.8 s/min. Plus extra register reads and AP2CONN writes (debug mux) at each wake, which adds ~tens of microseconds to each wake. Not a connectivity fault; a small battery/CPU cost.

## 4. Other devices (public)
- GitHub code search shows the same strings in all MediaTek 4.19 trees (Xiaomi mt6877/mt6893, Realme, Nothing mt6878/6886 BUS_CR names). A user-space report on a Dimensity device with stock 6.6 kernel (criollojoel10/rubyx-kernel66-lab, docs/95) lists "114 `ahb_apb_timeout` bus timeouts" at boot on the stock ROM, "does not break the connection, Wi-Fi stable" (saved in `thirdparty/rubyx/95.md`). So stock firmware very likely prints it too (probably unverified for this exact tablet). I found no GSI-specific report and no vendor fix.

## 5. Candidate fixes (ranked)
1. Do nothing / accept. Zero risk. Cost is small (see above); the earlier verdict (harmless noise) is consistent.
2. Reduce FW-own to driver-own transitions at runtime: `iw dev wlan0 set power_save off` (currently on). Hypothesis: chip stays driver-own while idle, dumps drop sharply, at the cost of higher Wi-Fi idle current (needs measuring; Wi-Fi standby is ~few tens of mA more). Reversible instantly (`set power_save on`). Risk: low.
3. Persistent variant of 2: add `PowerSave 0` (CAM) to `/vendor/firmware/wifi.cfg` through Magisk overlay (driver reads key "PowerSave", default `Param_PowerModeMax` = framework decides). Same trade-off; applies at driver load. Risk: low-medium (wrong file = Wi-Fi may fail to init; Magisk overlay can be removed in recovery/safe mode).
4. Binary-patch the `checkbushang` call out of `asicConnac2xWfdmaReInit` in `wlan_drv_gen4m.ko`, or make `consys_bus_hang_dump_c` return early in `conninfra.ko`, shipped via Magisk overlay. Removes the noise and the register traffic while keeping all real error paths in `CheckBusHang` for other callers (conninfra patch hits every caller). Risk: medium-high: CFI/modversions module, no source to rebuild, module that fails to load = no Wi-Fi/BT/GPS; first check the modules are loaded after Magisk's mount (they load from /vendor/lib/modules via modules.load; if loaded from vendor_boot ramdisk the overlay is too late). Not recommended unless noise matters.
5. Firmware from another build: unlikely to help (the dump is in the host driver, not the firmware). Not recommended.
6. Hide only in userspace (reduce logd cost): printk lines are always written to the kernel ring; logd reading `/dev/kmsg` is the extra ~1.8 s/min. Disabling kernel logging in logd (`logd.kernel` / `ro.logd.kernel` is boot-time) is a ROM-build prop, low value.

## 6. Phase-2 experiments (state-changing, run when the screen test is finished)
Common: `S=<SERIAL>`; count with `adb -s $S shell 'su -c "dmesg | grep -c ahb_apb_timeout"'` before/after a 60 s window (screen on, idle). Revert for all: re-enable what you changed.
- E1 (best first): `su -c "iw dev wlan0 set power_save off"`, wait 60 s, count dumps and note hif_thread CPU; also `dumpsys batterystats`/current_now over 5 min. Revert: `iw dev wlan0 set power_save on`.
- E2: see whether Android's per-beacon wake or ARP is the driver: `su -c "iw dev wlan0 link"` (DTIM unaffected) and `dmesg | grep -c halSetDriverOwn` per 60 s vs dumps (expect equal counts, proves the chain). Read-only.
- E3: compare dump rate with the AP DTIM period changed, only if you control the AP (DTIM 3 should cut wakes ~3x). No device change.
- E4: `PowerSave 0` in `/vendor/firmware/wifi.cfg` overlay (Magisk module with `system`-less path `vendor/firmware/wifi.cfg`, keep the 8 existing lines), toggle Wi-Fi once, verify `/proc/net/wlan/cfg` shows it. Revert: disable module, reboot.
- E5 (only if E1 shows a clean win and you want it persistent without power cost, otherwise skip): module patch test on a copy in /data/local/tmp with `insmod` impossible while loaded; needs a reboot test with a Magisk overlay; keep a stock copy; recover via Magisk safe mode (volume down at boot) or removing /data/adb/modules/<id>.
- Not worth testing: PerfMonPeriod, dbgLevel (`/proc/net/wlan/dbgLevel`) and TxHangFullDumpMode: the print is conninfra pr_info and not tied to them. DBGLOG level lowering would only silence the `halSetDriverOwn`/`halSetFWOwn` INFO lines (2 of ~16 lines per wake).

## 7. Open items / uncertainty
- Stock ROM behavior not captured; stock probably identical (same modules, same driver).
- Register field meaning is from code comments only; no public CR map for MT6877 conn_infra beyond those comments.
- The exact cause of the 2.6/s rate (vs 10/s beacons) is not reconciled: wakes are bursty and the chip sometimes stays awake.

## Phase 2 results (2026-12-06)
Setup: screen on and unlocked (Awake before and after every window), idle, 60 s windows, lines counted by dmesg timestamp (dmesg not cleared). Dump = cluster of `ahb_apb_timeout` lines less than 20 ms apart. Driver-own = `halSetDriverOwn ... DRIVER OWN Done`, FW-own = `halSetFWOwn ... FW OWN:1`. hif_thread CPU = utime+stime delta of /proc/<pid>/stat. Only state change: `iw dev wlan0 set power_save off`/`on`; restored to on.

| Window | PS | lines (`ahb_apb_timeout`) | dumps | driver-own | FW-own | lines/min | hif_thread CPU (s/60 s) |
|---|---|---|---|---|---|---|---|
| E2 a | on | 155 | 138 | 139 | 139 | 154 | 0.78 |
| E2 b | on | 157 | 143 | 143 | 143 | 156 | 0.90 |
| E1 a (clean rerun) | off | 59 | 59 | 0 | 0 | 59 | 0.31 |
| E1 b (clean rerun) | off | 59 | 59 | 0 | 0 | 59 | 0.34 |

(A first E1 run was contaminated: I turned power save back on in parallel during it; its numbers are discarded. A third PS-on window afterwards: 154 lines, 143 dumps, 136 driver-own, 0.80 s, consistent with E2.)

Battery current (`/sys/class/power_supply/battery/current_now`, 12 samples at 5 s, raw units, sign varies): the tablet was on USB the whole time (`usb/online=1`, `charger/online=1`, `ac=0`). On USB, NOT VALID:

| PS | mean raw | min | max |
|---|---|---|---|
| on (E2 a / E2 b / extra) | -400 / -550 / -708 | -3600..-7900 | 1800..4200 |
| off (rerun a / b) | -50 / -200 | -4200 | 3000 |

The values swing between positive and negative and are dominated by the charger path, so no conclusion on power cost is possible. Owner chose an unplugged measurement instead: `/data/local/tmp/wifi_ps_current.sh` (prepared, not run; log `/data/local/tmp/wifi_ps_current.log`).

Conclusion:
- E2 confirmed the wake to dump chain with power save on: dumps = driver-own = FW-own within 1 to 7 per minute (138/139, 143/143, 143/136; the small offsets are window-edge and clustering effects). About 1 dump per driver-own wake, so ~2.4 wakes/s.
- PS off cut dumps from ~140 to 59 per minute (-58 %), lines from ~155 to 59 per minute, and hif_thread CPU from ~0.84 s to ~0.33 s per minute (-60 %). With PS off there are 0 driver-own/FW-own transitions (chip stays driver-own).
- New finding: the remaining 59 dumps/min (about 1 per second) are NOT from halSetDriverOwn. They match the 1000 ms perf-monitor timer or another periodic caller, so PS off does not remove the noise entirely; section 3's "other possible callers" are not zero at idle.
- Cost in current: not measurable on USB. Pending the unplugged run.

## Phase 2b: battery current unplugged (2026-12-06 15:33-15:37)

On-device script /data/local/tmp/wifi_ps_current.sh, USB disconnected (all power_supply online=0), screen on + keyguard dismissed every 30 s, idle, 18 samples of battery current_now (µA) per 90 s phase.

| Power save | Mean current | Range | ahb_apb_timeout lines / 90 s |
|---|---|---|---|
| on | 354 mA | 322-488 mA | 152 |
| off | 407 mA | 388-430 mA | 64 |

Power save off costs about +53 mA (+15 %) with the screen on, to cut the log lines by about 58 %. The trap restored power save on (log: `END power_save=Power save: on`).

**Verdict: keep power save on and accept the log lines.** They are an unconditional debug dump on every driver-own wake (plus a ~1/s periodic source), not a fault. Power save off costs battery for no user-visible gain. A binary patch of the module is not worth the risk (Wi-Fi + BT + GPS loss if it fails to load). Closed.
