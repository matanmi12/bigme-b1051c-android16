#!/bin/bash
S=<SERIAL>; A(){ adb -s $S "$@"; }; SP=/private/tmp/claude-501/s/497387657035/scratchpad
R=~/Desktop/Bigme/$(cat $SP/gsrun); LOG=~/Desktop/Bigme/research/phase-c/DEVICE-LOG-20261208-lab5.md
n=$1; pre=$2; echo "- $(date +%T) run $n: setprop: $pre ; 3 shade cycles via cmd statusbar" >> $LOG
A shell "su -c 'setprop vendor.debug.hwc.shim.perf 2; $pre'"; sleep 1
A shell input keyevent HOME; sleep 2; A logcat -c
A logcat -b all -v threadtime > $R/$n.full.log 2>/dev/null </dev/null & lp=$!; sleep 1
t0=$(A shell 'date +%s.%N' | tr -d '\r')
for i in 1 2 3; do A shell cmd statusbar expand-notifications; sleep 2.5; A shell cmd statusbar collapse; sleep 2.5; done
t1=$(A shell 'date +%s.%N' | tr -d '\r'); sleep 2; kill $lp; wait $lp 2>/dev/null
echo "t0=$t0 t1=$t1 comp0=0 comp1=0 sf0=0 sf1=0 tck=100" > $R/$n.win; echo "$t0 0" > $R/$n.isc
cp $R/$n.full.log $R/$n.log; python3 $SP/lab5s/lab_an.py $R/$n.log $R/$n.win $R/$n.isc | tee $R/$n.summary
