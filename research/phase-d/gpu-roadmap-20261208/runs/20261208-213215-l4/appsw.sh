#!/bin/bash
# usage: appsw.sh <rundir> <name> [passes]: app switches (full-frame Regal commits), log hwcshim
RD=$1; N=$2; K=${3:-3}; S=<SERIAL>; D="adb -s $S shell"
"$(dirname "$0")/wake.sh"
$D "logcat -c"; adb -s $S logcat -b all -v threadtime > $RD/$N.full.log 2>/dev/null </dev/null & lp=$!
for i in $(seq $K); do $D "am start -n com.android.deskclock/.DeskClock >/dev/null; sleep 3; am start -n com.android.settings/.Settings >/dev/null; sleep 3; input keyevent KEYCODE_HOME; sleep 3"; done
kill $lp; wait $lp 2>/dev/null; grep hwcshim $RD/$N.full.log > $RD/$N.log
grep -E "selftest\(dither\)|dither self-test|verify\(dither\)|DEAD|mismatch|ret=-1|kernel-reject|fused dither" $RD/$N.log | cut -c1-230
