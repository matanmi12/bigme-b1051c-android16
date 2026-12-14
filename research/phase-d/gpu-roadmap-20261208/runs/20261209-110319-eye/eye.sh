#!/bin/bash
# usage: /abs/path/eye.sh <cpu|paced|gpu|check|off> [pace_ms for paced, default from paced_n.txt or 37]
E="$(cd "$(dirname "$0")" && pwd)"; S=<SERIAL>; P=vendor.debug.hwc.shim
ST=$1; T0=$(date +%s)
CLK=/sys/kernel/ged/hal/custom_boost_gpu_freq
BAD='ret=-1|kernel-reject|\bDEAD\b|MISMATCH|mismatch|GROSS|fused dither failed|GPU job.*(timeout|fail)|DISABLED for the life'
[ -f "$E/pid0.txt" ] || { echo "no pid0.txt"; exit 2; }
PID0=$(cat "$E/pid0.txt")
A() { adb -s $S shell "$@" 2>/dev/null | tr -d '\r'; }
R() { adb -s $S shell "su -c '$*'" 2>/dev/null | tr -d '\r'; }       # root command
gp() { R "getprop $P.$1"; }
sp() { R "setprop $P.$1 $2"; }
pid() { R "pidof android.hardware.graphics.composer@2.3-service"; }
temp() { R "cat /sys/class/thermal/thermal_zone4/temp"; }
wake() { "$E/wake.sh" >/dev/null 2>&1; }
LP=; WP=
cleanup() { touch "$E/wdstop"; [ -n "$LP" ] && kill $LP 2>/dev/null; [ -n "$WP" ] && kill $WP 2>/dev/null; wait 2>/dev/null; rm -f "$E/wdstop"; }
trap cleanup EXIT
fail() { echo "FAIL $ST: $*"; do_off_quiet; exit 3; }
do_off_quiet() { sp gpu 0; sp perf 0; sp gpu_post 0; sp gpu_modes 0; sp gpu_snap 0; sp gpu_var 0; sp pace_ms 0; R "echo 37 > $CLK" >/dev/null; rm -f "$E/armed"; }
safety() { local p; p=$(pid); [ "$p" = "$PID0" ] || fail "composer pid $p != $PID0"; [ "$(A 'logcat -b crash -d | wc -l')" = 0 ] || fail "crash buffer not empty"; }
# force commits and look for "gpu live: left"; sets LEFT=yes|no
force_left() {
  LEFT=no; A "logcat -c"
  for i in 1 2 3 4; do
    A "input keyevent KEYCODE_HOME; sleep 2; am start -n com.android.settings/.Settings >/dev/null; sleep 2; input keyevent KEYCODE_HOME; sleep 2"
    if A "logcat -d -b all | grep -c 'gpu live: left'" | grep -qv '^0$'; then LEFT=yes; return; fi
  done
}
common() { wake; safety; sp smooth 2; sp perf 0; [ "$ST" = off ] || A "svc power stayon usb" >/dev/null; }
leave_live() {   # gpu 0 + confirm left if it was on
  local was; was=$(gp gpu)
  sp gpu 0; sp gpu_post 0; sp gpu_modes 0; sp gpu_snap 0; sp gpu_var 0
  if [ "$was" = 2 ] || [ -f "$E/armed" ]; then force_left; [ "$LEFT" = yes ] || fail "armed but 'gpu live: left' not seen after forced commits"; else LEFT=not-needed; A "logcat -c"; fi
  rm -f "$E/armed"
}
case $ST in
 cpu|paced)
  common
  leave_live
  N=0; [ "$ST" = paced ] && N=${2:-$(cat "$E/paced_n.txt" 2>/dev/null || echo 37)}
  sp pace_ms $N; R "echo 37 > $CLK"
  A "am start -n com.android.settings/.Settings >/dev/null; sleep 2"
  safety
  v="gpu=$(gp gpu) post=$(gp gpu_post) modes=$(gp gpu_modes) pace_ms=$(gp pace_ms) smooth=$(gp smooth) perf=$(gp perf) clock=$(R cat $CLK)/$(R cat /sys/kernel/ged/hal/current_freqency)"
  [ "$(gp gpu)" = 0 ] && [ "$(gp pace_ms)" = "$N" ] && [ "$(gp smooth)" = 2 ] && [ "$(R cat $CLK)" = 37 ] || fail "readback $v"
  echo "OK $ST: $v pid=$(pid) left=$LEFT stayon=$(A 'settings get global stay_on_while_plugged_in') mtktscpu=$(temp) t=$(( $(date +%s)-T0 ))s"
  ;;
 gpu)
  common
  if [ "$(gp gpu)" = 2 ] && [ "$(gp gpu_var)" = 2 ] && [ -f "$E/armed" ]; then
     echo "OK gpu: already ARMED var=2, nothing done pid=$(pid) clock=$(R cat $CLK)/$(R cat /sys/kernel/ged/hal/current_freqency) t=$(( $(date +%s)-T0 ))s"; exit 0; fi
  [ "$(gp gpu)" = 2 ] && { sp gpu 0; force_left; }       # not armed with var 2: reset first
  rm -f "$E/armed" "$E/wdstop" "$E/watchdog"
  R "echo 0 > $CLK"; [ "$(R cat $CLK)" = 0 ] || fail "clock readback $(R cat $CLK)"
  sp pace_ms 0
  A "input keyevent KEYCODE_HOME; sleep 1; am start -n com.android.settings/.Settings >/dev/null; sleep 3"
  A "logcat -c"
  adb -s $S logcat -b all -v threadtime > "$E/gpu_arm.full.log" 2>/dev/null </dev/null & LP=$!
  ( while [ ! -f "$E/wdstop" ]; do
      if grep -v thermal_changed "$E/gpu_arm.full.log" | grep -E "$BAD|Fatal signal|Tombstone written" | grep -q .; then sp gpu 0; echo WATCHDOG > "$E/watchdog"; break; fi; sleep 0.4; done ) & WP=$!
  sp perf 2; sp smooth 2; sp gpu_modes 1; sp gpu_post 2; sp gpu_var 2; sp gpu_verify 8; sp gpu_snap 0; sp gpu 2
  sleep 3
  R "/data/local/tmp/gs_play /dev/input/event5 /data/local/tmp/gs_vslow.txt"; sleep 1.5
  ok=0
  for i in 1 2 3 4 5; do
    A "am start -n com.android.deskclock/.DeskClock >/dev/null; sleep 3; am start -n com.android.settings/.Settings >/dev/null; sleep 3; input keyevent KEYCODE_HOME; sleep 3"
    [ -f "$E/watchdog" ] && break
    if grep -q "ARMED after.*var=2 (asked 2)" "$E/gpu_arm.full.log" && grep "perf1-live" "$E/gpu_arm.full.log" | grep -q "var=2"; then ok=1; break; fi
    grep -q "variant 2 failed" "$E/gpu_arm.full.log" && break
  done
  sp perf 0; touch "$E/wdstop"; kill $LP 2>/dev/null; wait $LP $WP 2>/dev/null; LP=; WP=
  grep hwcshim "$E/gpu_arm.full.log" | grep -E "gpu live|dither|verify\(|variant" | grep -v EINK_UPDATE > "$E/gpu_arm.lines"
  [ -f "$E/watchdog" ] && fail "watchdog tripped: $(grep -E "$BAD" "$E/gpu_arm.full.log" | grep -v thermal_changed | head -1 | cut -c1-200)"
  [ $ok = 1 ] || fail "not armed with var=2 after arming passes (see $E/gpu_arm.lines)"
  touch "$E/armed"
  A "input keyevent KEYCODE_HOME; sleep 1; am start -n com.android.settings/.Settings >/dev/null; sleep 2"
  safety
  nd=$(grep -cE "selftest\(dither\)|dither self-test passed|verify\(dither\)" "$E/gpu_arm.lines")
  echo "OK gpu: ARMED var=2 (asked 2) perf1-live var=2 seen, dither_lines=$nd gpu=$(gp gpu) var=$(gp gpu_var) post=$(gp gpu_post) modes=$(gp gpu_modes) pace_ms=$(gp pace_ms) smooth=$(gp smooth) perf=$(gp perf) clock=$(R cat $CLK)/$(R cat /sys/kernel/ged/hal/current_freqency) pid=$(pid) mtktscpu=$(temp) t=$(( $(date +%s)-T0 ))s"
  ;;
 check)
  p=$(pid); c=$(A 'logcat -b crash -d | wc -l')
  bad=$(A "logcat -d -b all" | grep -v thermal_changed | grep -E "hwcshim.*($BAD)|Fatal signal|Tombstone written" | head -3 | cut -c1-200)
  armedlog=$(A "logcat -d -b all" | grep -c "gpu live: ARMED")
  echo "CHECK pid=$p (expected $PID0 $([ "$p" = "$PID0" ] && echo OK || echo CHANGED)) crash=$c gpu=$(gp gpu) var=$(gp gpu_var) post=$(gp gpu_post) modes=$(gp gpu_modes) pace_ms=$(gp pace_ms) smooth=$(gp smooth) perf=$(gp perf) clock=$(R cat $CLK)/$(R cat /sys/kernel/ged/hal/current_freqency) mtktscpu=$(temp) armed_marker=$([ -f "$E/armed" ] && echo yes || echo no) bad_lines=[${bad:-none}] t=$(( $(date +%s)-T0 ))s"
  ;;
 off)
  common
  leave_live
  sp perf 0; sp pace_ms 0; R "echo 37 > $CLK"
  A "settings put global stay_on_while_plugged_in 0; input keyevent KEYCODE_HOME"
  [ "$(R cat $CLK)" = 37 ] && [ "$(gp gpu)" = 0 ] || fail "readback"
  echo "OK off: gpu=$(gp gpu) post=$(gp gpu_post) modes=$(gp gpu_modes) snap=$(gp gpu_snap) var=$(gp gpu_var) pace_ms=$(gp pace_ms) perf=$(gp perf) smooth=$(gp smooth) clock=$(R cat $CLK)/$(R cat /sys/module/ged/parameters/gpu_cust_boost_freq) left=$LEFT stayon=$(A 'settings get global stay_on_while_plugged_in') pid=$(pid) crash=$(A 'logcat -b crash -d | wc -l') t=$(( $(date +%s)-T0 ))s"
  ;;
 *) echo "usage: $0 cpu|paced [N]|gpu|check|off"; exit 1;;
esac
