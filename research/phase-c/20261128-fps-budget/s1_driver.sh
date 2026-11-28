#!/bin/bash
# usage: s1_driver.sh   (runs sections B and C; sets/restores props)
S=<SERIAL>
O=~/Desktop/Bigme/research/phase-c/20261128-fps-budget
A() { adb -s $S shell "$1"; }
CP=android.hardware.graphics.composer@2.3-service
round() { # label drags
  local L=$1 N=${2:-6} cmd=""
  A "input swipe 1500 1900 1500 700 400"; sleep 1.5
  for i in $(seq 1 $((N/2))); do cmd="$cmd input swipe 1500 1900 1500 700 3000; input swipe 1500 700 1500 1900 3000;"; done
  A "logcat -c; C=\$(pidof $CP); F=\$(pidof surfaceflinger); c0=\$(awk '{print \$14+\$15}' /proc/\$C/stat); f0=\$(awk '{print \$14+\$15}' /proc/\$F/stat); u0=\$(awk '{print int(\$1*1000)}' /proc/uptime); $cmd c1=\$(awk '{print \$14+\$15}' /proc/\$C/stat); f1=\$(awk '{print \$14+\$15}' /proc/\$F/stat); u1=\$(awk '{print int(\$1*1000)}' /proc/uptime); echo wall_ms=\$((u1-u0)) composer_cpu_ms=\$(( (c1-c0)*10 )) sf_cpu_ms=\$(( (f1-f0)*10 )) composer_pid=\$C sf_pid=\$F" > $O/s1_${L}_stats.txt
  A "logcat -d -s hwcshim" > $O/s1_${L}_hwcshim.log
  echo "$L $(cat $O/s1_${L}_stats.txt) perf_lines=$(grep -c 'perf n=60' $O/s1_${L}_hwcshim.log)"
}
mode() { A "setprop vendor.xrz.global_refresh_mode $1"; sleep 2; }
openset() { A "input keyevent WAKEUP; wm dismiss-keyguard; am start -W -n com.android.settings/.Settings >/dev/null"; sleep 2; }
openset
# B1
for r in 1 2 3; do mode 178; round B1_178_r$r; mode 179; round B1_179_r$r; done
# B2
mode 180; round B2_180_r1
# B3 perf=2
mode 178; A "setprop vendor.debug.hwc.shim.perf 2"; round B3_178_perf2 2; A "setprop vendor.debug.hwc.shim.perf 1"
# restore for tests
mode 178
ab() { # tag prop base var1 [var2]   : alternate base,var..., 2 rounds each
  local tag=$1 prop=$2 base=$3; shift 3
  for r in 1 2; do
    A "setprop $prop '$base'"; sleep 1; round ${tag}_base_r$r
    for v in "$@"; do A "setprop $prop '$v'"; sleep 1; round ${tag}_v${v}_r$r; done
  done
  A "setprop $prop '$base'"
}
ab C1 vendor.debug.hwc.shim.color_threads "" 6 8
ab C2 vendor.debug.hwc.shim.vivid_fast 1 0
ab C3 vendor.xrz.anti_flicker_enabled 1 0
ab C4 vendor.xrz.disable_eink_vsync_for_fast 1 0
# C5
lum() { A "dumpsys SurfaceFlinger | grep -i -E 'luma|RegionSampling|sampling'" > $O/s1_$1_lumadump.txt; }
for r in 1 2; do round C5_base_r$r; lum C5_base_r$r; done
A "setprop debug.sf.luma_sampling 0; setprop ctl.restart surfaceflinger"; sleep 25; openset; A "pidof surfaceflinger"
for r in 1 2; do round C5_luma0_r$r; lum C5_luma0_r$r; done
A "setprop debug.sf.luma_sampling ''; setprop ctl.restart surfaceflinger"; sleep 25; openset
round C5_base_r3; lum C5_base_r3
echo DRIVER_DONE
