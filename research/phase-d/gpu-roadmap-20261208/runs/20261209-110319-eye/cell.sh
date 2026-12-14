#!/bin/bash
# usage: cell.sh <rundir> <tag> <cell a|b|c|g|s> <rep>   (smooth/gpu knobs are set by the caller)
RD=$1; T=$2; C=$3; R=$4; N=${T}_${C}_r${R}
"$(dirname "$0")/wake.sh"
S=<SERIAL>; D="adb -s $S shell"; P=vendor.debug.hwc.shim; PID0=$(cat "$(dirname "$0")/pid0.txt")
tick() { $D "su -c 'cat /proc/$PID0/stat'" | tr -d '\r' | awk '{print $14+$15}'; }
abort() { $D "su -c 'setprop $P.gpu 0; setprop $P.perf 0; setprop $P.gpu_post 0; setprop $P.gpu_modes 0'"; echo "ABORT $1" | tee -a $RD/abort.txt; exit 9; }
cur=$($D "su -c 'pidof android.hardware.graphics.composer@2.3-service'" | tr -d '\r'); [ "$cur" = "$PID0" ] || abort "pid changed $cur"
case $C in
 a) pre='input keyevent KEYCODE_HOME; sleep 1; am start -a android.settings.SETTINGS >/dev/null; sleep 2'
    act='input swipe 900 3 900 1400 400; sleep 2; input swipe 900 1400 900 100 300; sleep 2' ;;
 b) pre='input keyevent KEYCODE_HOME; sleep 2'
    act='am start -n com.android.deskclock/.DeskClock >/dev/null; sleep 3; am start -a android.settings.SETTINGS >/dev/null; sleep 3; input keyevent KEYCODE_HOME; sleep 3' ;;
 c) pre='am start -a android.settings.SETTINGS >/dev/null; sleep 2'
    act='am start -a android.settings.DISPLAY_SETTINGS >/dev/null; sleep 3; input keyevent KEYCODE_BACK; sleep 3' ;;
 g) pre='input keyevent KEYCODE_HOME; sleep 1; am start -n com.android.settings/.Settings >/dev/null; sleep 2.5'
    act="su -c 'sh -c \"/data/local/tmp/gs_play /dev/input/event5 /data/local/tmp/gs_drag15.txt\"'; sleep 2" ;;
esac
$D "$pre"
$D "su -c 'setprop $P.perf 2'"; sleep 1
$D "logcat -c"
adb -s $S logcat -b all -v threadtime > $RD/$N.full.log 2>/dev/null </dev/null & lp=$!
$D "su -c 'sh /data/local/tmp/samp.sh /data/local/tmp/sp_$N'" & sp=$!
sleep 1
T0=$(tick); t0=$(date +%s.%N)
$D "$act"
t1=$(date +%s.%N); T1=$(tick)
$D "su -c 'setprop $P.perf 0'"; sleep 0.7
$D "su -c 'touch /data/local/tmp/sp_$N.stop'"; wait $sp
kill $lp 2>/dev/null; wait $lp 2>/dev/null
$D "cat /data/local/tmp/sp_$N.gpu" | tr -d '\r' > $RD/$N.gpu; $D "su -c 'rm -f /data/local/tmp/sp_$N.*'"
echo "$N ticks=$((T1-T0)) dur=$(echo "$t1-$t0"|bc) t0=$t0 t1=$t1" | tee -a $RD/ticks.txt
grep -E "hwcshim" $RD/$N.full.log > $RD/$N.log
echo "  perf1=$(grep -c 'perf1 mode' $RD/$N.log) live=$(grep -c 'perf1-live' $RD/$N.log)" | tee -a $RD/ticks.txt
bad=$(grep -E "ret=-1|kernel-reject|DEAD|DITHER self-test mismatch|fused dither failed|GPU job.*(timeout|fail)|thermal.*(throttl|shutdown|critical|warn)|Fatal signal|Tombstone written" $RD/$N.full.log | grep -v thermal_changed | head -3)
[ -n "$bad" ] && { echo "$bad" | tee -a $RD/abort.txt; abort "bad line in $N"; }
cr=$($D "logcat -b crash -d | wc -l" | tr -d '\r'); [ "$cr" = 0 ] || abort "crash buffer $cr"
cur=$($D "su -c 'pidof android.hardware.graphics.composer@2.3-service'" | tr -d '\r'); [ "$cur" = "$PID0" ] || abort "pid changed $cur"
