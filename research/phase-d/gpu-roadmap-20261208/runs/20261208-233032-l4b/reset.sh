#!/bin/bash
# usage: reset.sh <rundir> <name>: gpu 0 + forced commits, confirm "gpu live: left"
RD=$1; N=$2; S=<SERIAL>; D="adb -s $S shell"; P=vendor.debug.hwc.shim
"$(dirname "$0")/wake.sh"
$D "logcat -c"
adb -s $S logcat -b all -v threadtime > $RD/$N.full.log 2>/dev/null </dev/null & lp=$!
$D "su -c 'setprop $P.gpu 0; setprop $P.gpu_post 0; setprop $P.gpu_modes 0; setprop $P.perf 0'"; sleep 1
for i in 1 2 3 4 5 6; do
  $D "input keyevent KEYCODE_HOME; sleep 2; am start -n com.android.settings/.Settings >/dev/null; sleep 2; input keyevent KEYCODE_HOME; sleep 2"
  grep -q "gpu live: left" $RD/$N.full.log && break
done
kill $lp 2>/dev/null; wait $lp 2>/dev/null
grep "gpu live: left" $RD/$N.full.log | cut -c1-250 | head -2 || true
grep -q "gpu live: left" $RD/$N.full.log && echo RESET-OK || echo RESET-FAILED
