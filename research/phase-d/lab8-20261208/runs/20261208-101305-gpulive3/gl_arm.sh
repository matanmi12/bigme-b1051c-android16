#!/bin/bash
S=<SERIAL>; A(){ adb -s $S "$@"; }; R=$(cat /private/tmp/claude-501/s/497387657035/scratchpad/gl_dir); P=vendor.debug.hwc.shim
A shell input keyevent HOME; sleep 1; A shell 'am start -n com.android.settings/.Settings' >/dev/null 2>&1; sleep 2
A shell 'su -c "dmesg -c > /dev/null"'; A logcat -c
adb -s $S logcat -b all -v threadtime > $R/arm.log 2>/dev/null </dev/null & lp=$!
bash $R/gl_watch.sh arm & wp=$!
sleep 3
A shell "su -c 'c=\$(pidof android.hardware.graphics.composer@2.3-service); echo pid=\$c \$(grep VmRSS /proc/\$c/status) fds=\$(ls /proc/\$c/fd | wc -l)'" | tr -d '\r' > $R/arm.pre
echo "arm at $(date +%T)" > $R/arm.times
A shell "su -c 'setprop $P.gpu_var 0; setprop $P.gpu_verify 8; setprop $P.gpu_cmp 30; setprop $P.gpu 2'"
sleep 3
A shell "su -c 'sh /data/local/tmp/gl_win.sh /data/local/tmp/gs_vslow.txt /data/local/tmp/gw_arm'"
sleep 2
A shell "cat /data/local/tmp/gw_arm.win" > $R/arm.win
grep -E "gpu live|ARMED|DISABLED" $R/arm.log | cut -c1-400
echo watchdog: $(cat $R/arm.watchdog 2>/dev/null)
echo "$R/arm.log stays logging pid $lp watch $wp" ; echo $lp $wp > $R/arm.pids
