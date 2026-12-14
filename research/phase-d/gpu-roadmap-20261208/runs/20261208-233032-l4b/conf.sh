#!/bin/bash
# usage: conf.sh <rundir> <tag> <snap>   (clock node set by caller)
RD=$1; T=$2; SNAP=$3; export SNAP
S=<SERIAL>
$RD/arm.sh $RD arm_$T 2>&1 | grep -v Warning | grep -E "ARMED|self-test passed|selftest\(dither\)|verify\(dither\) #[0-9]|WATCHDOG" | sort -u | cut -c1-240
[ -f $RD/arm_$T.watchdog ] && { echo ARM-WATCHDOG; exit 9; }
adb -s $S shell "su -c 'setprop vendor.debug.hwc.shim.perf 0; cat /sys/kernel/ged/hal/current_freqency; getprop vendor.debug.hwc.shim.gpu_snap'"
for c in b c g; do for r in 1 2 3; do $RD/cell.sh $RD ${T} $c $r 2>&1 | grep -v Warning || exit 8; [ -s $RD/abort.txt ] && exit 7; done; done
