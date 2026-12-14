#!/system/bin/sh
# Runs before HALs start. Seed the properties Bigme's framework would set; harmless on stock
# (values identical to stock), required on a GSI. 'ro.' props are only settable if unset.
MODDIR=${0%/*}
[ -f "$MODDIR/disable" ] && exit 0
sp() { resetprop -n "$1" "$2" 2>/dev/null; }
sp ro.vendor.xrz.screen_type 33
sp ro.sf.lcd_density 350          # owner choice 2026-10-21 (stock Bigme 300, GSI default 213)
for kv in default_anti_alias=0 default_anti_flicker=1 default_auto_clean=1 default_bleach_bg_color=10 default_brightness_level=0 default_color_enhance=70 default_contrast_level=0 default_refresh_frequency=0 default_refresh_mode=178 default_text_enhance=0 default_text_plus=0 display_policy_version=6 normal_standby_enable=1 pen_type=1 phy_rotation=270 sytlus_type=0; do
  sp "ro.vendor.xrz.${kv%%=*}" "${kv#*=}"
done
for kv in anti_alias_enabled=0 anti_flicker_enabled=0 antutu_test=0 auto_clean_enabled=1 bootanimation_refresh_mode=180 check_commit=0 clean_frequency=0 disable_cursor_blink=0 disable_eink_vsync=1 disable_eink_vsync_for_fast=1 disable_inputmethod_fullscreen=1 enable_gpu_image_process=1 enable_home_clean=0 force_global_refresh_mode=-1 fps_limit=0 global_brightness_level=0 global_color_enhance=0 global_color_mode=0 global_contrast=0 global_text_enhance=0 gray_256_dither=0 hwc.color_restoration_suppoort=1 hwc.image_smoothing_suppoort=1 hwc_idle=1 is_scrolling=0 light_limit_level=0 logo_refresh_mode=-2147483471 regal_support=1 scroll_flip_type=1 touchevent.disable=0; do
  sp "vendor.xrz.${kv%%=*}" "${kv#*=}"
done
# Anti-shake (Bigme's anti-flicker): the vendor HWC writes "1"/"0" to eink_debug/anti_flicker before every full-screen
# commit (vendor.xrz.anti_flicker_enabled). Stock's /system/etc/init/init.eink.rc opened these nodes (0666); on the GSI
# they stay read-only and every write failed (the feature did nothing, one error line per commit). The SELinux side is
# in sepolicy.rule. Owner-tested 2026-10-21: smoother scrolling.
for n in anti_flicker clean_a2 anti_alias; do chmod 0666 /sys/kernel/debug/eink_debug/$n 2>/dev/null; done
# Shim defaults: quiet log, fix ON. (Override from adb shell as root at any time.)
sp vendor.debug.hwc.shim.log 1
sp vendor.debug.hwc.shim.commit_use_ct 1
# Vivid (3D colour stages) in the fast modes too (owner 2026-10-22: Fast looked greyer without it; ~15 % more composer
# CPU, same cadence). Also keeps the pen's box passes on the same tables as the page (thin lines beside strokes otherwise).
sp vendor.debug.hwc.shim.vivid_fast 1
# OKLCh chroma +60 % on top of the active colour profile (owner 2026-10-22, colour A/B round 2: pastels +20 %, skin +33 %, greys stay
# neutral; 100 darkens skin twice as much). research/phase-d/color-baseline-2026-10-22/round2/RESULTS.md
sp vendor.debug.hwc.shim.ok_sat 60
# Color pipeline v2 (2026-11-28 owner eye test): gamut-aware chroma (G4) + tetrahedral stock-LUT sampling
sp vendor.debug.hwc.shim.gamut 1
sp vendor.debug.hwc.shim.lut_interp 1
# B6 Color: luminance-adaptive contrast in the 3D colour table (owner eye test 2026-11-28: "looks excellent"); 0 = the 0.1.57 look
sp vendor.debug.hwc.shim.con_b6 1
# Text enhancement: off by default (adds ~40 ms per full-page refresh in HD 256 / Regal); 50 = owner-tested strength
sp vendor.debug.hwc.shim.text 0
# HD 256 smoothing on our own pass in Regal / HD (owner 2026-10-26, eye A/B on the baseline card: "looking better";
# the calibrated table lost the same evening). research/phase-d/color/HD256-SMOOTHING.md
# 0.1.65: 2 = the CFA-aware blue-noise mask dither (stateless, same 16 levels, owner A/B 2026-12-08: preferred over Floyd-Steinberg);
# 1 = Floyd-Steinberg as in 0.1.38..0.1.64 (set it from a root shell to compare; the next boot sets 2 again).
sp vendor.debug.hwc.shim.smooth 2
# A full refresh / the sleep picture after a Fast or Extreme update re-sent that commit's dither (3 / 6): 1-bit
# instead of 16 levels (dmesg 2026-10-26). Dither 0 for both (owner A/B: "looks better now").
sp vendor.debug.hwc.shim.gc16_prep 1
sp vendor.debug.hwc.shim.standby_dither 0
# End of a scroll in HD 256 / Regal: the frame again in the app's mode instead of a GC16 (owner 2026-11-28: too many
# flashes in Regal; 1 = the vendor-style full refresh, the shim's default).
sp vendor.debug.hwc.shim.scroll_clean 2
# Blend (pixel_interp, 0.1.61; owner A/B 2026-12-06): per-pixel tetrahedral color conversion (smooth gradients) in 2 = still-only
# mode: interactive commits (page turn, scroll, pen, keyboard, video) stay nearest, tetra runs only in the settled pass
# (settled refresh, scroll end, wake) and never in Pen mode. 0 = off. The E-Ink Control "Blend" tile / Color tab writes a
# pref and re-applies it at every boot, so a user's "off" overrides this default (same as scroll_clean).
sp vendor.debug.hwc.shim.pixel_interp 2
# Scroll wait (0.1.62; owner eye test 2026-12-08: 0 > 20 > 40): while a scroll runs the vendor HWC's fixed 120 ms per-frame wait
# ("skip,wait for next frame") is cut to this many ms (0 = none; -1 = stock). End-of-scroll cleanup unchanged.
sp vendor.debug.hwc.shim.scroll_wait_ms 0
# Client-target snapshot (0.1.63): two-phase colour pass + ring validation, no torn frames while scrolling (13 % of commits at stock wait, 2-4 % at wait 0, 0 with it on the tablet 2026-12-08); 0 = the 0.1.62 pass.
sp vendor.debug.hwc.shim.ct_snap 1
# Capability flag (0.1.66): the shim in this module supports GPU rendering; E-Ink Control reads it and offers the GPU switch only when it is 1.
sp vendor.debug.b1051c.gpu_cap 1
# Sleep picture (Lock & Sleep app, 0.1.35): the app publishes the panel's raw frame here as root; the composer (uid
# system, vendor domain; sepolicy.rule) only reads it. Pre-created so the labels are right from the first boot.
mkdir -p /data/vendor/b1051c/sleep && chown root:root /data/vendor/b1051c /data/vendor/b1051c/sleep \
  && chmod 0755 /data/vendor/b1051c /data/vendor/b1051c/sleep && restorecon -R /data/vendor/b1051c 2>/dev/null
# Stock color LUTs g_c001 / g_c002 (Bigme's data: NOT shipped in this module, never published). The installer
# (inkognito.py luts --push) puts them on the tablet from the user's own firmware: adb pushes them to the drop box
# below, this step checks them (size + SHA-256 of the tested firmware B1051C_R_4.9.0), keeps a private copy in
# /data/adb/b1051c/lut (survives module updates and ROM updates) and installs them for the composer, which reads
# /data/vendor/b1051c/color/g_c00N.rgb (vendor_data_file, readable by the composer: sepolicy.rule). Missing or wrong
# files are not an error: the shim skips the stock-LUT stage and logs one warning (the colors are a little less saturated).
# Test hook: LUT_ROOT=<dir> prefixes every path (host test, dev-tests/test_lut_module.py).
LUT_ROOT=${LUT_ROOT:-}
LUT_DROP=$LUT_ROOT/data/local/tmp/b1051c-lut; LUT_KEEP=$LUT_ROOT/data/adb/b1051c/lut; LUT_DST=$LUT_ROOT/data/vendor/b1051c/color
lut_ok() {   # file, expected sha256: exactly 786432 bytes and the right hash
  [ -f "$1" ] && [ "$(wc -c < "$1" 2>/dev/null | tr -d ' ')" = 786432 ] && [ "$(sha256sum "$1" 2>/dev/null | cut -c1-64)" = "$2" ]
}
lut_install() {
  mkdir -p "$LUT_DST" "$LUT_KEEP" 2>/dev/null
  chown root:root "$LUT_ROOT/data/vendor/b1051c" "$LUT_DST" 2>/dev/null; chmod 0755 "$LUT_DST" 2>/dev/null; chmod 0700 "$LUT_KEEP" 2>/dev/null
  have=0
  for n in 1 2; do
    case $n in 1) want=b618749fb44c40ec6c389055987e7f8401720c902bbcdad4db5c41343dfa8a8f;; 2) want=e71c4c8fc34b66a41f3123e53cd332a86a1ce177089d39ae1614808741a37ebb;; esac
    f=g_c00$n.rgb
    if [ -f "$LUT_DROP/$f" ]; then       # a new copy from the installer: only a verified file replaces the kept one
      if lut_ok "$LUT_DROP/$f" $want; then cp "$LUT_DROP/$f" "$LUT_KEEP/$f.new" && mv "$LUT_KEEP/$f.new" "$LUT_KEEP/$f" \
        && log -t b1051c-compat "color LUT $f: installed from the drop box"
      else log -t b1051c-compat "color LUT $f in the drop box is not the stock B1051C_R_4.9.0 table: ignored"; fi
      rm -f "$LUT_DROP/$f"
    fi
    if lut_ok "$LUT_KEEP/$f" $want; then
      lut_ok "$LUT_DST/$f" $want || { cp "$LUT_KEEP/$f" "$LUT_DST/$f.new" && mv "$LUT_DST/$f.new" "$LUT_DST/$f"; }
      chown root:root "$LUT_DST/$f" 2>/dev/null; chmod 0644 "$LUT_DST/$f" 2>/dev/null
      have=$((have+1))
    else
      rm -f "$LUT_DST/$f"                # never leave a wrong file where the composer reads it
    fi
  done
  rmdir "$LUT_DROP" 2>/dev/null
  restorecon -R "$LUT_DST" 2>/dev/null
  [ $have = 2 ] || log -t b1051c-compat "color LUTs: $have of 2 present; stock-LUT stage skipped (send them with: python inkognito.py luts --push)"
}
lut_install

# Boot display (2026-10-19 boot captures, research/phase-c/20261019-140815-boot-capture):
#  - SurfaceFlinger reads the phh backpressure switches once, at start; service.sh set them only after boot, so the
#    boot SF always ran with backpressure (= the Mali wedge; "one SF restart clears it" was the restart reading them).
#  - SF spent 10.1 s priming 93 shaders before it showed anything; useless on e-ink.
#  - The shim needs CLIENT composition (SF 1008); until boot_completed the boot animation was a DEVICE layer and the
#    vendor HWC skipped every panel update ("No dirty region", eink_update=0 for 43 s).
# TrebleDroid/phh GSI: /system/phh, or the build fingerprint. The directory survives fingerprint spoofing modules and
# "Securize" (review 2026-10-21: with only the fingerprint, every display fix was skipped after a spoof).
case "$([ -d /system/phh ] && echo phh-gsi; getprop ro.build.fingerprint)" in *treble*|*tdgsi*|*phh*)
  resetprop persist.sys.phh.enable_sf_gl_backpressure false
  resetprop persist.sys.phh.enable_sf_hwc_backpressure false
  [ -f "$MODDIR/prime_shader_cache" ] || resetprop service.sf.prime_shader_cache 0
  # shim: whole-buffer damage for every new layer buffer while booting (SF sends none for ~2 s at first)
  [ -f "$MODDIR/no_boot_damage" ] || resetprop vendor.debug.hwc.shim.boot_damage 1
  if [ ! -f "$MODDIR/keep_hw_overlays" ]; then
    (
      last=""; n=0
      while [ "$(getprop sys.boot_completed)" != 1 ] && [ $n -lt 1200 ]; do
        p=$(pidof surfaceflinger)
        if [ -n "$p" ] && [ "$p" != "$last" ] && service check SurfaceFlinger 2>/dev/null | grep -q found \
           && service call SurfaceFlinger 1008 i32 1 >/dev/null 2>&1; then
          log -t b1051c-compat "boot: HW overlays disabled (SF 1008) for surfaceflinger pid $p"
          last=$p
        fi
        n=$((n+1)); sleep 0.2
      done
      resetprop vendor.debug.hwc.shim.boot_damage 0
    ) &
  fi
;; esac
# Wi-Fi-only unit: the vendor modem init (ccci_mdinit / ccci3_mdinit: class core, priority -20, RT I/O) has no modem
# to start. On the GSI it spins ~31 s at boot (9.4 -> 40.1 s) retrying a property read SELinux denies, ~100 denials/s,
# right while SurfaceFlinger and the boot animation start (2026-10-19). It ends with status 0 and changes nothing, so
# stop it as soon as init starts it. Opt out: touch $MODDIR/keep_ccci_mdinit
if [ ! -f "$MODDIR/keep_ccci_mdinit" ]; then
  (
    done0=0; done3=0; n=0
    while [ $n -lt 300 ] && { [ $done0 = 0 ] || [ $done3 = 0 ]; }; do
      if [ "$(getprop init.svc.ccci_mdinit)" = running ]; then setprop ctl.stop ccci_mdinit; done0=1
        log -t b1051c-compat "ccci_mdinit stopped (Wi-Fi only, no modem)"; fi
      if [ "$(getprop init.svc.ccci3_mdinit)" = running ]; then setprop ctl.stop ccci3_mdinit; done3=1; fi
      [ "$(getprop init.svc.ccci3_mdinit)" = stopped ] && done3=1
      n=$((n+1)); sleep 0.1
    done
  ) &
fi
