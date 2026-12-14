#!/bin/bash
# usage: arm.sh <rundir> <name>: arm gpu live (static Settings, very slow drag, then full-frame Regal commits)
RD=$1; N=$2; S=<SERIAL>; D="adb -s $S shell"; P=vendor.debug.hwc.shim
"$(dirname "$0")/wake.sh"
$D "input keyevent KEYCODE_HOME; sleep 1; am start -n com.android.settings/.Settings >/dev/null; sleep 3"
$D "logcat -c"
adb -s $S logcat -b all -v threadtime > $RD/$N.full.log 2>/dev/null </dev/null & lp=$!
( while [ ! -f $RD/$N.wdstop ]; do
  if grep -v thermal_changed $RD/$N.full.log | grep -q -E 'DISABLED|MISMATCH|mismatch|GROSS|kernel-reject|ret=-1|DEAD|fused dither failed|GPU job.*(timeout|fail)|Fatal signal|Tombstone written'; then
    $D "su -c 'setprop $P.gpu 0'"; echo "WATCHDOG $(date +%T)" > $RD/$N.watchdog; break; fi; sleep 0.4; done ) & wp=$!
$D "su -c 'setprop $P.gpu 0; setprop $P.gpu_post 0; setprop $P.gpu_modes 0'"; sleep 3
$D "su -c 'setprop $P.perf 2; setprop $P.smooth 2; setprop $P.gpu_modes 1; setprop $P.gpu_post 2; setprop $P.gpu_var ${VAR:-0}; setprop $P.gpu_verify 8; setprop $P.gpu_snap ${SNAP:-0}; setprop $P.gpu 2'"
echo "armed props set $(date +%T)" > $RD/$N.times
sleep 3
$D "su -c '/data/local/tmp/gs_play /dev/input/event5 /data/local/tmp/gs_vslow.txt'"; sleep 1.5
echo "after vslow: $(grep -c 'gpu live' $RD/$N.full.log) gpu live lines"; grep -E "gpu live: (ARMED|selftest|dither)" $RD/$N.full.log | cut -c1-300
for i in 1 2 3; do
  $D "am start -n com.android.deskclock/.DeskClock >/dev/null; sleep 3; am start -n com.android.settings/.Settings >/dev/null; sleep 3; input keyevent KEYCODE_HOME; sleep 3"
  echo "after app-switch pass $i"; grep -E "gpu live: (ARMED|selftest|dither)|verify\(dither\)" $RD/$N.full.log | cut -c1-300 | tail -6
  [ -f $RD/$N.watchdog ] && break
done
touch $RD/$N.wdstop; kill $lp 2>/dev/null; wait $lp $wp 2>/dev/null
$D "su -c 'setprop $P.perf 0'"
grep hwcshim $RD/$N.full.log > $RD/$N.log
cat $RD/$N.watchdog 2>/dev/null
