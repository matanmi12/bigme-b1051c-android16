#!/bin/bash
# usage: drv.sh   skip-copy A/B driver (device selected by scratchpad a.sh wrapper)
A=/private/tmp/claude-501/-Users-owner-Desktop-Bigme/5ee7b3a7-9672-4fc3-9aeb-9239433e79f1/scratchpad/a.sh
O=~/Desktop/Bigme/research/phase-c/20261128-skipcopy
CP=android.hardware.graphics.composer@2.3-service
N=6; GC0=31504892
cmdsw=""; for i in $(seq 1 $((N/2))); do cmdsw="$cmdsw input swipe 1500 1900 1500 700 3000; input swipe 1500 700 1500 1900 3000;"; done; cmdsw="${cmdsw%;}"
st() { # label seconds-or-swipes ; cmd
  local L=$1; shift
  $A shell "logcat -c; C=\$(pidof $CP); F=\$(pidof surfaceflinger); c0=\$(awk '{print \$14+\$15}' /proc/\$C/stat); f0=\$(awk '{print \$14+\$15}' /proc/\$F/stat); u0=\$(awk '{print int(\$1*1000)}' /proc/uptime); $*; c1=\$(awk '{print \$14+\$15}' /proc/\$C/stat); f1=\$(awk '{print \$14+\$15}' /proc/\$F/stat); u1=\$(awk '{print int(\$1*1000)}' /proc/uptime); echo wall_ms=\$((u1-u0)) composer_cpu_ms=\$(( (c1-c0)*10 )) sf_cpu_ms=\$(( (f1-f0)*10 )) composer_pid=\$C" > $O/${L}_stats.txt
  $A shell "logcat -d -s hwcshim" > $O/${L}_hwcshim.log
  $A shell "logcat -d -b kernel 2>/dev/null | grep -iE 'error|fail' | tail -5; dmesg 2>/dev/null | tail -300 | grep -iE 'eink.*(err|fail)|mtk_drm.*err'" > $O/${L}_kerr.txt 2>&1
}
shot() { $A shell "screencap" > $O/$1.raw; }
for M in 178 180; do
  $A shell "setprop vendor.xrz.global_refresh_mode $M"; sleep 2
  $A shell "input keyevent WAKEUP; am start -W -n com.android.settings/.Settings >/dev/null"; sleep 2
  $A shell "input swipe 1500 1900 1500 700 400"; sleep 2
  for r in 1 2 3 4 5 6; do
    SC=$(( (r-1) % 3 ))
    $A shell "setprop vendor.debug.hwc.shim.skip_copy $SC"; sleep 1
    st drag_${M}_sc${SC}_r$r "$cmdsw"
    sleep 1.5; shot drag_${M}_sc${SC}_r${r}_a
    G=$($A shell "getprop vendor.debug.hwc.shim.gc16_req" | tr -d '\r'); G=${G:-0}
    $A shell "setprop vendor.debug.hwc.shim.gc16_req $((G+1))"; sleep 4; shot drag_${M}_sc${SC}_r${r}_b
    echo "$M sc$SC r$r $(cat $O/drag_${M}_sc${SC}_r${r}_stats.txt)"
  done
  for SC in 0 1 2; do
    $A shell "setprop vendor.debug.hwc.shim.skip_copy $SC"; sleep 1
    st idle_${M}_sc${SC} "sleep 60"
    echo "idle $M sc$SC $(cat $O/idle_${M}_sc${SC}_stats.txt)"
  done
done
echo DONE
