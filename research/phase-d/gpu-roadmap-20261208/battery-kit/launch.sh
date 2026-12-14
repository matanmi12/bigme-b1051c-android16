#!/bin/bash
# launch.sh - Mac side of the unattended battery run.
#   launch.sh SERIAL [--dry] [--poll SECONDS] [--results DIR] [--current-unit uA|mA|nA]   start, poll, pull, analyse
#   launch.sh SERIAL --attach /data/local/tmp/batt-<ts> [...]                              (re)attach to a run already started
# SERIAL is the adb serial, e.g. <LAN_IP>:5555 for Wi-Fi adb. Needs: adb, python3, perl (for timeouts). Cable unplugged
# is the point: the run lives on the device (setsid + nohup) and survives an adb drop; polling tolerates drops.
set -u
KIT="$(cd "$(dirname "$0")" && pwd)"
SER=${1:-}; [ -n "$SER" ] || { sed -n 2,6p "$0"; exit 2; }; shift
DRY=0; POLL=60; RES=; ATTACH=; UNIT=uA; MINPCT=; MEAS=; ORDER=
while [ $# -gt 0 ]; do
  case $1 in
    --dry) DRY=1 ;;
    --poll) POLL=$2; shift ;;
    --results) RES=$2; shift ;;
    --attach) ATTACH=$2; shift ;;
    --current-unit) UNIT=$2; shift ;;
    --min-pct) MINPCT=$2; shift ;;
    --meas) MEAS=$2; shift ;;
    --order) ORDER=$2; shift ;;
    *) echo "unknown arg $1"; exit 2 ;;
  esac
  shift
done
A() { local t=$1; shift; perl -e 'alarm shift; exec @ARGV' "$t" adb -s "$SER" "$@"; }   # adb with a hard timeout
R() { A "${T:-30}" shell "su -c '$*'" 2>/dev/null | tr -d '\r'; }
say() { echo "[$(date +%H:%M:%S)] $*"; }

if [ -n "$ATTACH" ]; then
  OUT=$ATTACH
else
  TS=$(date +%Y%m%d-%H%M%S); OUT=/data/local/tmp/batt-$TS
  A 20 get-state >/dev/null 2>&1 || { say "adb: $SER not reachable"; exit 3; }
  [ "$(R id -u)" = 0 ] || { say "su does not give root"; exit 3; }
  for f in gs_play gs_drag15.txt; do
    [ "$(R "[ -f /data/local/tmp/$f ] && echo yes")" = yes ] || { say "missing /data/local/tmp/$f on the device"; exit 3; }
  done
  [ "$(R dumpsys battery | grep -c 'status: 3')" = 1 ] || { say "battery is not discharging (unplug the cable first)"; exit 3; }
  A 60 push "$KIT/batt_run.sh" /data/local/tmp/batt_run.sh >/dev/null || { say "push failed"; exit 3; }
  ARGS="--out $OUT"; [ $DRY = 1 ] && ARGS="$ARGS --dry"; [ -n "$MINPCT" ] && ARGS="$ARGS --min-pct $MINPCT"; [ -n "$MEAS" ] && ARGS="$ARGS --meas $MEAS"; [ -n "$ORDER" ] && ARGS="$ARGS --order \"$ORDER\""
  R "mkdir -p $OUT; chmod 755 /data/local/tmp/batt_run.sh"
  say "starting detached: batt_run.sh $ARGS"
  # setsid+nohup, all fds redirected: adb returns at once and the run survives the adb session
  A 30 shell "su -c 'setsid nohup sh /data/local/tmp/batt_run.sh $ARGS > $OUT/stdout.log 2>&1 < /dev/null &'" >/dev/null 2>&1
  sleep 5
  [ "$(R "[ -f $OUT/run.log ] && echo yes")" = yes ] || { say "run.log did not appear: start failed"; exit 4; }
  say "started; device dir $OUT"
  say "you can unplug the cable now if you were on USB (the battery check at the start needs it unplugged already)"
fi

[ -n "$RES" ] || RES="$KIT/results/$(basename "$OUT")"
if [ $DRY = 1 ]; then MAXW=3600; else MAXW=14400; fi
waited=0; fails=0
while :; do
  d=$(T=25 R "[ -f $OUT/DONE ] && cat $OUT/DONE")
  if [ -n "$d" ]; then say "DONE marker: $d"; break; fi
  last=$(T=25 R "tail -n 1 $OUT/run.log")
  if [ -z "$last" ]; then
    fails=$((fails + 1)); say "poll: no answer ($fails); will retry (adb drop?)"
    case $SER in *:*) perl -e 'alarm shift; exec @ARGV' 15 adb connect "$SER" >/dev/null 2>&1 ;; esac
  else
    fails=0; say "poll: $last"
  fi
  [ $waited -ge $MAXW ] && { say "gave up waiting after ${MAXW}s; the run may still be going on the device. Re-attach: $0 $SER --attach $OUT"; exit 5; }
  sleep "$POLL"; waited=$((waited + POLL))
done

mkdir -p "$RES"
A 300 pull "$OUT/." "$RES/" >/dev/null 2>&1 || say "adb pull reported a problem (check $RES)"
say "pulled to $RES"
case $d in *"status=OK"*) : ;; *) say "WARNING: run did not finish OK; see $RES/run.log" ;; esac
python3 -I "$KIT/analyze.py" "$RES" --current-unit "$UNIT"
say "restore check (device): $(grep restored "$RES/run.log" | tail -n 1)"
say "left on device: $OUT (rm -r when happy)"
