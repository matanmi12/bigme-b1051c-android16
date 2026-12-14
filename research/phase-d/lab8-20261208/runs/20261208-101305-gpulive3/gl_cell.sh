#!/bin/bash
# usage: gl_cell.sh name   : drag15 + shade x3 + app open/home x3 + idle 8s; logs in gl_dir
S=<SERIAL>; A(){ adb -s $S "$@"; }; SP=/private/tmp/claude-501/s/497387657035/scratchpad
R=$(cat $SP/gl_dir); n=$1; P=vendor.debug.hwc.shim
A shell input keyevent HOME; sleep 1; A shell 'am start -n com.android.settings/.Settings' >/dev/null 2>&1; sleep 2
A shell 'input swipe 1500 300 1500 1500 200'; sleep 2
A shell 'su -c "dmesg -c > /dev/null"'
A logcat -c; adb -s $S logcat -b all -v threadtime > $R/$n.log 2>/dev/null </dev/null & lp=$!
sleep 1
bash $R/gl_watch.sh $n & wp=$!
A shell "su -c 'c=\$(pidof android.hardware.graphics.composer@2.3-service); echo pid=\$c sf=\$(pidof surfaceflinger) \$(grep VmRSS /proc/\$c/status) \$(grep -E \"^Pss:\" /proc/\$c/smaps_rollup) fds=\$(ls /proc/\$c/fd | wc -l) gpu=\$(getprop $P.gpu)'" | tr -d '\r' > $R/$n.pre
A shell "su -c 'sh /data/local/tmp/gl_win.sh /data/local/tmp/$PLAYF /data/local/tmp/gw_$n'"
A shell "cat /data/local/tmp/gw_$n.win" > $R/$n.win; A shell "cat /data/local/tmp/gw_$n.isc" > $R/$n.isc; A shell "cat /data/local/tmp/gw_$n.gpu" > $R/$n.gpuutil
ts=$(A shell 'date +%s.%N' | tr -d '\r')
if [ -z "$SHORT" ]; then
for i in 1 2 3; do A shell cmd statusbar expand-notifications; sleep 2; A shell cmd statusbar collapse; sleep 2; done
tb=$(A shell 'date +%s.%N' | tr -d '\r')
for i in 1 2 3; do A shell input keyevent HOME; sleep 2; A shell 'am start -n com.android.settings/.Settings' >/dev/null 2>&1; sleep 2.5; done
tc=$(A shell 'date +%s.%N' | tr -d '\r')
sleep 8
fi
td=$(A shell 'date +%s.%N' | tr -d '\r')
echo "shade=$ts app=$tb idle=$tc end=$td" > $R/$n.seg
A shell "su -c 'c=\$(pidof android.hardware.graphics.composer@2.3-service); echo pid=\$c sf=\$(pidof surfaceflinger) \$(grep VmRSS /proc/\$c/status) \$(grep -E \"^Pss:\" /proc/\$c/smaps_rollup) fds=\$(ls /proc/\$c/fd | wc -l)'" | tr -d '\r' > $R/$n.post
touch $R/$n.wdstop; kill $lp; wait $lp 2>/dev/null
A shell "su -c 'rm -f /data/local/tmp/gw_$n.*'"
A shell 'su -c "dmesg"' > $R/$n.dmesg.txt 2>&1
cat $R/$n.pre $R/$n.post; cat $R/$n.win; echo "perf1=$(grep -c ' perf1' $R/$n.log) ret-1=$(grep -c 'ret=-1' $R/$n.log) hwcshimWE=$(grep hwcshim $R/$n.log | grep -c -E ' [WE] ') DISABLED=$(grep -c DISABLED $R/$n.log) crash=$(grep -c -E 'DEBUG|tombstone|Fatal signal' $R/$n.log)"
