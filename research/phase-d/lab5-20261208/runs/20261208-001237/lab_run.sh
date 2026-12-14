#!/bin/bash
# lab_run.sh name "root setprop cmds" [playfile] [extra-window-script-args]
S=<SERIAL>; A(){ adb -s $S "$@"; }; SP=/private/tmp/claude-501/s/497387657035/scratchpad
R=~/Desktop/Bigme/$(cat $SP/gsrun); LOG=~/Desktop/Bigme/research/phase-c/DEVICE-LOG-20261208-lab5.md
n=$1; pre=$2; pf=${3:-gs_drag15.txt}
echo "- $(date +%T) run $n: setprop: $pre ; gesture $pf" >> $LOG
A shell "su -c 'setprop vendor.debug.hwc.shim.perf 2; $pre'"; sleep 1
A shell 'input swipe 900 300 900 1500 200'; sleep 2
A shell 'su -c "dmesg -c >/dev/null 2>&1"'; A logcat -c
A logcat -b all -v threadtime > $R/$n.full.log 2>/dev/null </dev/null & lp=$!
sleep 1
A shell "su -c 'sh /data/local/tmp/lab_win.sh /data/local/tmp/$pf /data/local/tmp/lw_$n'"
sleep 1; kill $lp; wait $lp 2>/dev/null
A shell "cat /data/local/tmp/lw_$n.win" > $R/$n.win; A shell "cat /data/local/tmp/lw_$n.isc" > $R/$n.isc; A shell "su -c 'rm -f /data/local/tmp/lw_$n.*'"
A shell 'su -c "dmesg"' > $R/$n.dmesg.txt 2>&1
grep -E "hwcshim|hwcomposer: threshold" $R/$n.full.log | sed 's/^\(.\{18\}\).* \(I\|W\|E\|D\) hwcshim *: /\1 hwcshim /' > /dev/null
cp $R/$n.full.log $R/$n.log
python3 $SP/lab5s/lab_an.py $R/$n.log $R/$n.win $R/$n.isc | tee $R/$n.summary
