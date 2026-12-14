#!/bin/bash
RD=$1; T=live950; export SNAP=0; S=<SERIAL>
t() { adb -s $S shell 'su -c "cat /sys/class/thermal/thermal_zone4/temp"' | tr -d '\r'; }
revert() { adb -s $S shell "su -c 'setprop vendor.debug.hwc.shim.gpu 0; echo 20 > /sys/kernel/ged/hal/custom_boost_gpu_freq'"; }
$RD/arm.sh $RD arm_$T 2>&1 | grep -v Warning | grep -E "ARMED|selftest|self-test|verify\(dither\)|WATCHDOG" | sort -u | cut -c1-240
[ -f $RD/arm_$T.watchdog ] && { revert; echo ARM-WATCHDOG; exit 9; }
for c in b c g; do for r in 1 2 3; do
 x=$(t); echo "temp before $c$r: $x"; [ "$x" -ge 70000 ] && { revert; echo "THERMAL STOP"; exit 6; }
 $RD/cell.sh $RD $T $c $r 2>&1 | grep -v Warning || exit 8; [ -s $RD/abort.txt ] && exit 7; done; done
