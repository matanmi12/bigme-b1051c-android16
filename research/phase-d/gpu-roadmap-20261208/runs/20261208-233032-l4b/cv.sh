#!/bin/bash
# usage: cv.sh <rundir> <tag> <var> <cells> <reps> [noarm]  ; clock set by caller; snap 0
RD=$1; T=$2; V=$3; CELLS=$4; REPS=$5; S=<SERIAL>
export SNAP=0 VAR=$V
t() { adb -s $S shell 'su -c "cat /sys/class/thermal/thermal_zone4/temp"' | tr -d '\r'; }
revert() { adb -s $S shell "su -c 'setprop vendor.debug.hwc.shim.gpu 0; echo 20 > /sys/kernel/ged/hal/custom_boost_gpu_freq'"; }
if [ "$6" != noarm ]; then
 $RD/arm.sh $RD arm_$T 2>&1 | grep -v Warning | grep -E "ARMED|selftest|self-test|verify|variant|WATCHDOG|fused" | sort -u | cut -c1-300
 [ -f $RD/arm_$T.watchdog ] && { echo ARM-WATCHDOG; exit 9; }
 grep -E "variant .* failed" $RD/arm_$T.log && { echo VARIANT-FAILED; exit 5; }
fi
for c in $CELLS; do for r in $(seq $REPS); do
 x=$(t); echo "temp before $c$r: $x"; [ "$x" -ge 70000 ] && { revert; echo "THERMAL STOP"; exit 6; }
 $RD/cell.sh $RD $T $c $r 2>&1 | grep -v Warning || exit 8; [ -s $RD/abort.txt ] && exit 7
 v=$(grep -h perf1-live $RD/${T}_${c}_r$r.log | grep -o "var=[0-9]" | sort | uniq -c | tr '\n' ' '); echo "  perf1-live $v"
done; done
