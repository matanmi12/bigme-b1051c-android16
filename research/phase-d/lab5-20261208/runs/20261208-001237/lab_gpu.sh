#!/bin/bash
# lab_gpu.sh name "root setprops (excluding gpu 1)" mix|drag
S=<SERIAL>; A(){ adb -s $S "$@"; }; SP=/private/tmp/claude-501/s/497387657035/scratchpad
R=~/Desktop/Bigme/$(cat $SP/gsrun); LOG=~/Desktop/Bigme/research/phase-c/DEVICE-LOG-20261208-lab5.md
n=$1; pre=$2; mode=${3:-drag}; P=vendor.debug.hwc.shim
chk(){ echo "$n $1 $(A shell "su -c 'c=\$(pidof android.hardware.graphics.composer@2.3-service); echo pid=\$c sf=\$(pidof surfaceflinger) \$(grep VmRSS /proc/\$c/status) fds=\$(ls /proc/\$c/fd|wc -l)'" | tr -d '\r')" | tee -a $R/rss-fd-series.txt; }
echo "- $(date +%T) run $n: setprop $pre ; $P.gpu 1 ; mode $mode" >> $LOG
A shell input keyevent HOME; A shell 'am start -n com.android.settings/.Settings' >/dev/null; sleep 2
A shell "su -c 'setprop $P.perf 2; $pre'"; sleep 1
A logcat -c; A logcat -b all -v threadtime > $R/$n.full.log 2>/dev/null </dev/null & lp=$!
A shell "su -c 'rm -f /data/local/tmp/lw_$n.stop; sh /data/local/tmp/lab_samp.sh /data/local/tmp/lw_$n.gf'" >/dev/null 2>&1 &
sleep 1; A shell "su -c 'setprop $P.gpu 1'"; sleep 3; chk start
if [ $mode = mix ]; then
 A shell 'su -c "/data/local/tmp/gs_play /dev/input/event5 /data/local/tmp/gs_a.txt"'; chk after-longdrag
 A shell 'su -c "/data/local/tmp/gs_play /dev/input/event5 /data/local/tmp/gs_b.txt"'
 for i in 1 2 3; do A shell cmd statusbar expand-notifications; sleep 1.5; A shell cmd statusbar collapse; sleep 1.5; done; chk after-shade
 for i in 1 2; do A shell 'am start -n com.android.settings/.Settings' >/dev/null; sleep 2; A shell input keyevent HOME; sleep 2; A shell 'am start -n com.android.settings/.Settings' >/dev/null; sleep 2; done
 A shell 'su -c "/data/local/tmp/gs_play /dev/input/event5 /data/local/tmp/gs_a.txt"'
 echo "t0=0 t1=0 comp0=0 comp1=0 sf0=0 sf1=0 tck=100" > $R/$n.win
else
 A shell "su -c 'sh /data/local/tmp/lab_win.sh /data/local/tmp/gs_drag15.txt /data/local/tmp/lw_$n 1'"
 A shell "cat /data/local/tmp/lw_$n.win" > $R/$n.win; A shell "cat /data/local/tmp/lw_$n.isc" > $R/$n.isc
fi
chk end-of-phase
A shell "su -c 'setprop $P.gpu 0; touch /data/local/tmp/lw_$n.stop'"; sleep 2
A shell "cat /data/local/tmp/lw_$n.gf" > $R/$n.gf; A shell "su -c 'rm -f /data/local/tmp/lw_$n.*'"
sleep 1; kill $lp; wait $lp 2>/dev/null; cp $R/$n.full.log $R/$n.log
echo "- $(date +%T) run $n done, gpu 0 set" >> $LOG
grep -E "hwcshim.*gpu" $R/$n.log | grep -vE "perf1-gpu" > $R/$n.gpulines
echo "$n: perf1=$(grep -c ' perf1 ' $R/$n.log) gpu-frames=$(grep -c perf1-gpu $R/$n.log) cmp=$(grep -c 'gpu cmp:' $R/$n.log) DISABLED=$(grep -c DISABLED $R/$n.log)"
