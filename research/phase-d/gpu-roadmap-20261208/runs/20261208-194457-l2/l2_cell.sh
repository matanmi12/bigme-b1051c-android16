#!/bin/bash
# usage: l2_cell.sh <rundir> <smooth> <cell> <rep>
RD=$1; S=$2; C=$3; R=$4
D="adb -s <SERIAL> shell"
P=vendor.debug.hwc.shim
PID0=1388
tick() { $D "su -c 'cat /proc/$PID0/stat'" | tr -d '\r' | awk '{print $14+$15}'; }
restore() { $D "su -c 'setprop $P.perf 0; setprop $P.smooth 1'"; }
cur=$($D "su -c 'pidof android.hardware.graphics.composer@2.3-service'" | tr -d '\r')
[ "$cur" = "$PID0" ] || { echo "ABORT pid changed $cur"; restore; exit 9; }
case $C in
 a) pre='input keyevent KEYCODE_HOME; sleep 1; am start -a android.settings.SETTINGS >/dev/null; sleep 2'
    act='input swipe 900 3 900 1400 400; sleep 2; input swipe 900 1400 900 100 300; sleep 2' ;;
 b) pre='input keyevent KEYCODE_HOME; sleep 2'
    act='am start -n com.android.deskclock/.DeskClock >/dev/null; sleep 3; am start -a android.settings.SETTINGS >/dev/null; sleep 3; input keyevent KEYCODE_HOME; sleep 3' ;;
 c) pre='am start -a android.settings.SETTINGS >/dev/null; sleep 2'
    act='am start -a android.settings.DISPLAY_SETTINGS >/dev/null; sleep 3; input keyevent KEYCODE_BACK; sleep 3' ;;
 d) pre='am start -n com.android.settings.intelligence/.search.SearchActivity >/dev/null; sleep 3'
    act='input text hello; sleep 1; input text world; sleep 2' ;;
 e) pre='am start -a android.settings.SETTINGS >/dev/null; sleep 2'
    act="su -c 'setprop $P.smooth $S'; sleep 1; am start -a android.settings.DISPLAY_SETTINGS >/dev/null; sleep 3; input keyevent KEYCODE_BACK; sleep 3" ;;
esac
$D "$pre"
if [ $C != e ]; then $D "su -c 'setprop $P.smooth $S'"; sleep 2; fi
$D "su -c 'setprop $P.perf 2'"; sleep 1
$D "logcat -c"
T0=$(tick)
$D "$act"
T1=$(tick)
$D "su -c 'setprop $P.perf 0'"
$D "logcat -d -s hwcshim" | tr -d '\r' | grep -E "perf1 |perf n=|ret=-1" > $RD/${C}_s${S}_r${R}.log
[ $C = d ] && $D 'input keyevent KEYCODE_BACK; sleep 1'
echo "$C s$S r$R ticks=$((T1-T0)) lines=$(grep -c 'perf1 mode' $RD/${C}_s${S}_r${R}.log)" | tee -a $RD/ticks.txt
grep -q "ret=-1" $RD/${C}_s${S}_r${R}.log && { echo "ABORT ret=-1"; restore; exit 8; }
cr=$($D "logcat -b crash -d | wc -l" | tr -d '\r'); [ "$cr" = 0 ] || { echo "ABORT crash buffer $cr"; restore; exit 7; }
cur=$($D "su -c 'pidof android.hardware.graphics.composer@2.3-service'" | tr -d '\r')
[ "$cur" = "$PID0" ] || { echo "ABORT pid changed $cur"; restore; exit 9; }
