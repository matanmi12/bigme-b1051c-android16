#!/system/bin/sh
# batt_run.sh - unattended battery-current comparison of 4 rendering configs (Bigme B1051C Pro, runs as root ON the device)
#
#   sh batt_run.sh --out /data/local/tmp/batt-<ts> [--dry] [--meas S] [--order "I A B C D"] [--min-pct N]
#   sh batt_run.sh --restore /data/local/tmp/batt-<ts>      (put everything back from orig.txt, nothing else)
#
# Cells: I = idle (CPU, screen on, no touch)   A = CPU (shim.gpu 0)
#        B = GPU live, gpu_boost -1 (clock stays at the idle index)   C = GPU live, boost 20   D = GPU live, boost 0
# Workload = replay of the recorded raw finger drag (gs_play + gs_drag15.txt) on the Settings list + 1 s pause, repeated.
#
# einkd facts (work/einkd/lab-scrollmodes/einkd.c): persist.b1051c.gpu_boost is re-read by einkd's prop block, which runs
# at most once per second on a turn of its poll loop (idle poll timeout 2 s, input wakes it), so a changed knob needs NO
# einkd restart, only >= 3 s of settle plus a warm-up replay (the first touch after a change may still use the old value).
# The knob only matters while shim.gpu == 2; -1 = einkd never writes the node. The node is written back to the value einkd
# read at ITS start, 2 s after the last activity. This script never writes the clock node and never kills anything.
#
# 32-bit safe: the only arithmetic is on centiseconds of uptime, tick deltas and small counters; raw battery values
# (uA/uV) are only copied to files, never multiplied.   Syntax: POSIX/mksh (no arrays, no [[ ]], no local, no awk/sed).

SYS=${SYS:-/sys}
PROCD=${PROCD:-/proc}
ALIVE=${ALIVE:-/proc}     # where a running child shows up as a directory (differs from PROCD only in the host simulation)
BASE=${BASE:-/data/local/tmp}
BATT=${BATT:-$SYS/class/power_supply/battery}
GED=$SYS/kernel/ged/hal
NODE=$GED/custom_boost_gpu_freq
CFREQ=$GED/current_freqency
P=vendor.debug.hwc.shim
PB=persist.b1051c
DEV=${DEV:-/dev/input/event5}
GSPLAY=$BASE/gs_play
DRAG=$BASE/gs_drag15.txt
COMPOSER=android.hardware.graphics.composer@2.3-service
BADRE='ret=-1|kernel-reject|DEAD|MISMATCH|mismatch|GROSS|fused dither failed|GPU job.*(timeout|fail)|DISABLED for the life|Fatal signal|Tombstone written'

OUT=; DRY=0; MEAS=; ORDER=; MINPCT=; RESTORE_ONLY=
while [ $# -gt 0 ]; do
  case $1 in
    --out) OUT=$2; shift ;;
    --dry) DRY=1 ;;
    --meas) MEAS=$2; shift ;;
    --order) ORDER=$2; shift ;;
    --min-pct) MINPCT=$2; shift ;;
    --restore) RESTORE_ONLY=$2; shift ;;
    *) echo "unknown arg $1"; exit 2 ;;
  esac
  shift
done
if [ $DRY = 1 ]; then
  : ${MEAS:=20}; : ${ORDER:=I A B C D}; : ${MINPCT:=30}
else
  : ${MEAS:=150}; : ${ORDER:=I A B C D D C B A A B C D I}; : ${MINPCT:=60}
fi
ABORT_PCT=${ABORT_PCT:-15}

# ---------------------------------------------------------------- helpers
log() { echo "$(date +%T) $*" >> "$OUT/run.log"; }
BASE_IP=
now_cs() {   # NOW_CS = uptime in centiseconds (no fork, small numbers)
  read -r up _ < "$PROCD/uptime"
  ip=${up%.*}; fr=${up#*.}; fr=${fr%${fr#??}}
  case $fr in 0?) fr=${fr#0} ;; esac
  [ -z "$fr" ] && fr=0
  BASE_IP=0      # ABSOLUTE uptime (analyze.py compares with the sampler timestamps; 2^31 cs = 248 days of uptime)
  NOW_CS=$(( (ip - BASE_IP) * 100 + fr ))
}
get_pid() { set -- $(pidof "$1" 2>/dev/null); echo "$1"; }
get_ticks() {   # utime+stime of a pid, NA if unreadable
  if [ -n "$1" ] && read -r a1 a2 a3 a4 a5 a6 a7 a8 a9 a10 a11 a12 a13 ut st _r 2>/dev/null < "$PROCD/$1/stat"; then
    echo $((ut + st))
  else
    echo NA
  fi
}
last_order() {   # highest kernel "update image:order=N" in the ring, -1 if none
  l=$(dmesg 2>/dev/null | grep 'update image:order=' | tail -n 1)
  [ -z "$l" ] && { echo -1; return; }
  o=${l#*order=}; echo "${o%%,*}"
}
gp() { getprop "$P.$1"; }
sp() { setprop "$P.$1" "$2"; }
fail_run() { REASON="$*"; log "ABORT: $REASON"; exit 9; }

# ---------------------------------------------------------------- originals / restore
save_orig() {
  {
    echo "shim_gpu=$(gp gpu)"
    echo "shim_gpu_modes=$(gp gpu_modes)"
    echo "shim_gpu_post=$(gp gpu_post)"
    echo "shim_gpu_var=$(gp gpu_var)"
    echo "shim_gpu_verify=$(gp gpu_verify)"
    echo "shim_gpu_snap=$(gp gpu_snap)"
    echo "p_boost=$(getprop $PB.gpu_boost)"
    echo "p_block=$(getprop $PB.gpu_block)"
    echo "s_timeout=$(settings get system screen_off_timeout)"
    echo "s_bmode=$(settings get system screen_brightness_mode)"
    echo "s_bright=$(settings get system screen_brightness)"
  } > "$OUT/orig.txt"
}
restore_all() {   # reads $OUT/orig.txt only; harmless to call twice
  [ -f "$OUT/orig.txt" ] || return 0
  while IFS== read -r k v; do
    case $k in
      shim_gpu|shim_gpu_modes|shim_gpu_post|shim_gpu_var|shim_gpu_verify|shim_gpu_snap|p_boost|p_block|s_timeout|s_bmode|s_bright)
        eval "O_$k=\$v" ;;
    esac
  done < "$OUT/orig.txt"
  setprop $P.gpu 0                       # leave GPU mode first (the shim logs "gpu live: left" on its next commit)
  setprop $PB.gpu_boost "$O_p_boost"
  setprop $P.gpu_modes "$O_shim_gpu_modes"
  setprop $P.gpu_post "$O_shim_gpu_post"
  setprop $P.gpu_var "$O_shim_gpu_var"
  setprop $P.gpu_verify "$O_shim_gpu_verify"
  setprop $P.gpu_snap "$O_shim_gpu_snap"
  case $REASON in
    composer*) log "NOT restoring $PB.gpu_block (composer pid changed: einkd's crash guard may have set it on purpose); current=$(getprop $PB.gpu_block) orig=$O_p_block" ;;
    *) setprop $PB.gpu_block "$O_p_block" ;;
  esac
  setprop $P.gpu "$O_shim_gpu"
  if [ "$O_s_timeout" = null ] || [ -z "$O_s_timeout" ]; then settings delete system screen_off_timeout; else settings put system screen_off_timeout "$O_s_timeout"; fi
  if [ "$O_s_bmode" = null ] || [ -z "$O_s_bmode" ]; then settings delete system screen_brightness_mode; else settings put system screen_brightness_mode "$O_s_bmode"; fi
  if [ "$O_s_bright" != null ] && [ -n "$O_s_bright" ]; then settings put system screen_brightness "$O_s_bright"; fi
  sleep 3
  rn=; read -r rn _ < "$NODE" 2>/dev/null
  log "restored: gpu=$(gp gpu) modes=$(gp gpu_modes) post=$(gp gpu_post) var=$(gp gpu_var) verify=$(gp gpu_verify) snap=$(gp gpu_snap) boost=$(getprop $PB.gpu_boost) block=$(getprop $PB.gpu_block) timeout=$(settings get system screen_off_timeout) bmode=$(settings get system screen_brightness_mode) clock_node=$rn"
}

SAMP_PID=; SAMP_STOP=; FIN=
stop_sampler() {
  if [ -n "$SAMP_PID" ]; then
    : > "$SAMP_STOP"
    wait $SAMP_PID 2>/dev/null
    SAMP_PID=
  fi
}
finish() {
  [ -n "$FIN" ] && return
  FIN=1
  stop_sampler
  [ -n "$RESTORE_ONLY" ] && return
  restore_all
  input keyevent KEYCODE_HOME
  rm -f "$BASE/batt_run.lock"
  if [ -z "$REASON" ] && [ "$CELLS_DONE" = "$CELLS_TOTAL" ]; then st=OK; else st="ABORT(${REASON:-incomplete})"; fi
  echo "DONE status=$st cells_done=$CELLS_DONE/$CELLS_TOTAL invalid=[${INVALID# }] end=$(date +%Y%m%d-%H%M%S)" > "$OUT/DONE"
  log "DONE status=$st"
}

# ---------------------------------------------------------------- restore-only mode
if [ -n "$RESTORE_ONLY" ]; then
  OUT=$RESTORE_ONLY; REASON=
  restore_all
  exit 0
fi

# ---------------------------------------------------------------- setup and preflight
[ -n "$OUT" ] || { echo "--out DIR required"; exit 2; }
mkdir -p "$OUT" || exit 2
REASON=; CELLS_DONE=0; CELLS_TOTAL=0; INVALID=
for c in $ORDER; do CELLS_TOTAL=$((CELLS_TOTAL + 1)); done
log "batt_run start dry=$DRY meas=$MEAS order=[$ORDER] out=$OUT"

if [ -f "$BASE/batt_run.lock" ]; then
  op=$(cat "$BASE/batt_run.lock")
  if [ -n "$op" ] && [ -d "$ALIVE/$op" ]; then
    echo "another batt_run is running (pid $op)" | tee -a "$OUT/run.log"
    echo "DONE status=ABORT(another run active) cells_done=0/$CELLS_TOTAL" > "$OUT/DONE"
    exit 3
  fi
fi
echo $$ > "$BASE/batt_run.lock"
trap finish EXIT
trap 'REASON=${REASON:-signal}; exit 143' INT TERM HUP

[ "$(id -u)" = 0 ] || fail_run "not root"
[ -f "$GSPLAY" ] || fail_run "missing $GSPLAY"
[ -f "$DRAG" ] || fail_run "missing $DRAG"
[ -e "$DEV" ] || fail_run "missing $DEV"
{ [ -r "$BATT/current_now" ] && [ -r "$BATT/voltage_now" ]; } || fail_run "battery nodes missing in $BATT"
read -r NODE0 _ < "$NODE" || fail_run "cannot read $NODE"
CPID=$(get_pid $COMPOSER); [ -n "$CPID" ] || fail_run "composer not running"
EPID=$(get_pid einkd)
case " $ORDER " in *" B "*|*" C "*|*" D "*) [ -n "$EPID" ] || fail_run "einkd not running (needed for the clock boost)" ;; esac

save_orig
{
  echo "== props"; getprop | grep -E 'hwc\.shim|b1051c'
  echo "== battery"; dumpsys battery
  for f in capacity status current_now current_avg voltage_now charge_counter charge_full temp; do v=; read -r v < "$BATT/$f" 2>/dev/null; echo "$f $v"; done
  echo "== clock node=$NODE0 pids composer=$CPID einkd=$EPID sf=$(get_pid surfaceflinger) system_server=$(get_pid system_server)"
  echo "== uname"; uname -a; getprop ro.build.fingerprint
} > "$OUT/preflight.txt" 2>&1
log "orig saved; node0=$NODE0 composer=$CPID einkd=$EPID gpu_block=$(getprop $PB.gpu_block)"

check_batt() {   # 0 ok, 1 not discharging, 2 charger; sets BPCT
  bd=$(dumpsys battery 2>/dev/null)
  case $bd in *"status: 3"*) : ;; *) return 1 ;; esac
  case $bd in *"AC powered: true"*|*"USB powered: true"*|*"Wireless powered: true"*|*"Dock powered: true"*) return 2 ;; esac
  read -r BPCT < "$BATT/capacity"
  return 0
}
check_batt; rc=$?
[ $rc = 1 ] && fail_run "battery is not discharging (status != 3)"
[ $rc = 2 ] && fail_run "a charger is connected"
[ "$BPCT" -ge "$MINPCT" ] || fail_run "battery $BPCT% < $MINPCT% (use --min-pct to override)"
log "battery $BPCT% discharging"

# screen stays on for the whole run; both settings are restored from orig.txt in finish()
settings put system screen_off_timeout 14400000
settings put system screen_brightness_mode 0

ensure_awake() {
  if dumpsys power | grep -q 'mWakefulness=Awake' && ! dumpsys window | grep -q 'isKeyguardShowing=true'; then return 0; fi
  input keyevent KEYCODE_WAKEUP; sleep 2; input keyevent 82; sleep 1; input swipe 1500 1500 1500 300 200; sleep 2
}
goto_settings() { input keyevent KEYCODE_HOME; sleep 1; am start -n com.android.settings/.Settings >/dev/null 2>&1; sleep 3; }
app_pass()  { am start -n com.android.deskclock/.DeskClock >/dev/null 2>&1; sleep 3; am start -n com.android.settings/.Settings >/dev/null 2>&1; sleep 3; input keyevent KEYCODE_HOME; sleep 3; }
left_pass() { input keyevent KEYCODE_HOME; sleep 2; am start -n com.android.settings/.Settings >/dev/null 2>&1; sleep 2; input keyevent KEYCODE_HOME; sleep 2; }
composer_ok() { [ "$(get_pid $COMPOSER)" = "$CPID" ]; }

# ---------------------------------------------------------------- configs
CUR_MODE=none; ARMED=0; ARMED_ASSUMED=0
[ "$(gp gpu)" = 2 ] && { ARMED=1; ARMED_ASSUMED=1; }

force_left() {
  logcat -c
  k=0
  while [ $k -lt 4 ]; do
    left_pass
    logcat -d -b all | grep -q 'gpu live: left' && return 0
    k=$((k + 1))
  done
  return 1
}
cfg_cpu() {
  CFG_NOTE=
  setprop $PB.gpu_boost -1
  sp gpu 0; sp gpu_post 0; sp gpu_modes 0; sp gpu_snap 0; sp gpu_var 0
  if [ $ARMED = 1 ]; then
    if force_left; then log "cfg cpu: 'gpu live: left' seen"
    elif [ $ARMED_ASSUMED = 1 ]; then log "cfg cpu: left not seen (GPU state at start was only assumed): continuing"
    else CFG_NOTE="left-not-confirmed"; log "cfg cpu: 'gpu live: left' NOT seen after forced commits"; return 1
    fi
  fi
  ARMED=0; ARMED_ASSUMED=0; CUR_MODE=cpu
  return 0
}
cfg_gpu() {   # $1 = boost index
  CFG_NOTE=
  setprop $PB.gpu_boost "$1"
  if [ $CUR_MODE = gpu ] && [ $ARMED = 1 ] && [ "$(gp gpu)" = 2 ] && composer_ok; then return 0; fi
  logcat -c
  sp gpu_modes 1; sp gpu_post 2; sp gpu_var 2; sp gpu_verify 8; sp gpu_snap 0; sp gpu 2
  sleep 3
  k=0
  while [ $k -lt 10 ]; do
    app_pass
    composer_ok || fail_run "composer pid changed while arming"
    if logcat -d -b all | grep 'gpu live: ARMED' | grep -q 'var=2'; then
      ARMED=1; ARMED_ASSUMED=0; CUR_MODE=gpu; log "cfg gpu: ARMED var=2 after $((k + 1)) pass(es)"; return 0
    fi
    if logcat -d -b all | grep hwcshim | grep -qE 'variant 2 failed|DISABLED for the life'; then break; fi
    k=$((k + 1))
  done
  CFG_NOTE="not-armed"; log "cfg gpu: NOT armed (gpu=$(gp gpu)); back to CPU"
  sp gpu 0; sp gpu_post 0; sp gpu_modes 0; sp gpu_snap 0; sp gpu_var 0; setprop $PB.gpu_boost -1
  ARMED=1; CUR_MODE=cpu   # may be half-armed: the next cfg_cpu insists on seeing 'left'
  return 1
}

# ---------------------------------------------------------------- replay calibration (also proves gs_play works)
ensure_awake; goto_settings
now_cs; RC0=$NOW_CS
"$GSPLAY" "$DEV" "$DRAG"
now_cs; DUR_CS=$((NOW_CS - RC0))
[ $DUR_CS -gt 500 ] || fail_run "calibration replay took only $DUR_CS cs: gs_play not working?"
PERIOD=$((DUR_CS + 100))
REPS=$(( (MEAS * 100 + PERIOD / 2) / PERIOD )); [ $REPS -ge 1 ] || REPS=1
TCELL=$((REPS * PERIOD))     # the idle cell lasts exactly as long
log "replay ${DUR_CS}cs, REPS=$REPS per cell, nominal window $((TCELL / 100)) s"
echo "reps=$REPS replay_cs=$DUR_CS tcell_cs=$TCELL meas=$MEAS dry=$DRY order=$ORDER node0=$NODE0" > "$OUT/params.txt"

# ---------------------------------------------------------------- sampler (background, output file $1)
sampler() {
  f=$1; i=0
  while [ ! -f "$f.stop" ]; do
    cur=; vol=; ni=; ci=; ck=
    read -r up _ < "$PROCD/uptime"
    read -r cur < "$BATT/current_now" 2>/dev/null
    read -r vol < "$BATT/voltage_now" 2>/dev/null
    read -r ni _ < "$NODE" 2>/dev/null
    read -r ci ck _ < "$CFREQ" 2>/dev/null
    echo "$up ${cur:-NA} ${vol:-NA} ${ni:-NA} ${ci:-NA} ${ck:-NA}" >> "$f"
    i=$((i + 1))
    if [ $((i % 10)) = 0 ]; then
      [ "$(get_pid $COMPOSER)" = "$CPID" ] || echo "composer pid changed" > "$OUT/abort.flag"
      bs=; read -r bs < "$BATT/status" 2>/dev/null
      [ "$bs" = Discharging ] || echo "battery status '$bs' (charger?)" > "$OUT/abort.flag"
      bp=; read -r bp < "$BATT/capacity" 2>/dev/null
      [ "${bp:-100}" -ge "$ABORT_PCT" ] || echo "battery $bp% below $ABORT_PCT%" > "$OUT/abort.flag"
    fi
    sleep 0.5
  done
}
check_flag() { [ -f "$OUT/abort.flag" ] && fail_run "$(cat "$OUT/abort.flag")"; }

# ---------------------------------------------------------------- one cell
run_cell() {   # $1 seq  $2 name
  seq=$1; name=$2
  CN=$(printf 'c%02d_%s' "$seq" "$name")
  META="$OUT/$CN.meta"; SAMP="$OUT/$CN.samp"
  valid=1; vnote=
  case $name in
    I) mode=cpu; boost=-1; exp=$NODE0; touch_wl=0 ;;
    A) mode=cpu; boost=-1; exp=$NODE0; touch_wl=1 ;;
    B) mode=gpu; boost=-1; exp=$NODE0; touch_wl=1 ;;
    C) mode=gpu; boost=20; exp=20; touch_wl=1 ;;
    D) mode=gpu; boost=0;  exp=0;  touch_wl=1 ;;
    *) fail_run "unknown cell $name" ;;
  esac
  log "=== cell $seq/$CELLS_TOTAL $name ($mode boost=$boost) battery=$(cat "$BATT/capacity")%"
  check_batt; rc=$?
  [ $rc = 1 ] && fail_run "battery not discharging"
  [ $rc = 2 ] && fail_run "charger appeared"
  [ "$BPCT" -ge "$ABORT_PCT" ] || fail_run "battery $BPCT% below $ABORT_PCT%"
  composer_ok || fail_run "composer pid changed ($CPID -> $(get_pid $COMPOSER))"
  ensure_awake
  if [ $mode = cpu ]; then cfg_cpu || { valid=0; vnote="$CFG_NOTE"; }
  else cfg_gpu $boost || { valid=0; vnote="$CFG_NOTE"; }
  fi
  composer_ok || fail_run "composer pid changed after config"
  goto_settings; sleep 4          # > einkd's 2 s hold and its 2 s idle re-read of the knob
  warm="n/a"
  if [ $valid = 1 ] && [ $touch_wl = 1 ]; then
    # warm-up: replay in the background while polling the clock node; the expected index must show up under touch
    w=0; seen=0; moved=0; polls=0; okw=0
    while [ $w -lt 3 ] && [ $okw = 0 ]; do
      "$GSPLAY" "$DEV" "$DRAG" &
      gpid=$!
      [ "$ALIVE" = /proc ] || /bin/sleep 0.15     # host simulation only: the stub registers itself a moment later
      while [ -d "$ALIVE/$gpid" ]; do
        ni=; read -r ni _ < "$NODE"; polls=$((polls + 1))
        [ "$ni" = "$exp" ] && seen=$((seen + 1))
        [ "$ni" = "$NODE0" ] || moved=$((moved + 1))
        sleep 0.25
      done
      wait $gpid
      w=$((w + 1))
      composer_ok || fail_run "composer pid changed in warm-up"
      if [ $boost -ge 0 ] && [ $mode = gpu ]; then
        [ $seen -gt 0 ] && okw=1
      else
        [ $moved = 0 ] && okw=1
      fi
    done
    warm="seen=$seen moved=$moved polls=$polls replays=$w"
    [ $okw = 1 ] || { valid=0; vnote="clock-not-as-expected(exp $exp; $warm)"; }
    log "warm-up: expected node idx $exp; $warm"
    goto_settings; sleep 4
  fi
  if [ $valid = 1 ]; then
    logcat -c
    rm -f "$OUT/abort.flag"
    SAMP_STOP="$SAMP.stop"; rm -f "$SAMP" "$SAMP_STOP"
    sampler "$SAMP" &
    SAMP_PID=$!
    sleep 1
    # ---- start snapshot
    uo0=$(last_order); now_cs; t0=$NOW_CS
    pC0=$(get_pid $COMPOSER); pE0=$(get_pid einkd); pF0=$(get_pid surfaceflinger); pS0=$(get_pid system_server)
    kC0=$(get_ticks "$pC0"); kE0=$(get_ticks "$pE0"); kF0=$(get_ticks "$pF0"); kS0=$(get_ticks "$pS0")
    read -r cc0 < "$BATT/charge_counter"; read -r lv0 < "$BATT/capacity"
    # ---- window
    n=0; durs=
    if [ $touch_wl = 1 ]; then
      while [ $n -lt $REPS ]; do
        now_cs; r0=$NOW_CS
        "$GSPLAY" "$DEV" "$DRAG"
        now_cs; durs="$durs $((NOW_CS - r0))"
        n=$((n + 1))
        check_flag
        sleep 1
      done
    else
      now_cs
      while [ $((NOW_CS - t0)) -lt $TCELL ]; do sleep 2; check_flag; now_cs; done
    fi
    # ---- end snapshot
    kC1=$(get_ticks "$pC0"); kE1=$(get_ticks "$pE0"); kF1=$(get_ticks "$pF0"); kS1=$(get_ticks "$pS0")
    now_cs; t1=$NOW_CS
    uo1=$(last_order)
    pC1=$(get_pid $COMPOSER); pE1=$(get_pid einkd); pF1=$(get_pid surfaceflinger); pS1=$(get_pid system_server)
    read -r cc1 < "$BATT/charge_counter"; read -r lv1 < "$BATT/capacity"
    stop_sampler
    check_flag
    composer_ok || fail_run "composer pid changed during $CN"
    [ "$pE0" = "$pE1" ] || { valid=0; vnote="$vnote einkd-restarted"; }
    [ "$pF0" = "$pF1" ] || { valid=0; vnote="$vnote surfaceflinger-restarted"; }
    [ "$pS0" = "$pS1" ] || { valid=0; vnote="$vnote system_server-restarted"; }
    # health scan (the logcat ring may have wrapped: best effort; einkd's guard and the pid checks are the main protection)
    logcat -d -b all | grep hwcshim | grep -v thermal_changed | grep -E 'gpu live|DISABLED|DEAD|mismatch|MISMATCH|variant|GPU job' | tail -n 60 > "$OUT/$CN.hwc.log"
    bad=$(logcat -d -b all | grep -v thermal_changed | grep -E "$BADRE" | head -n 3)
    if [ -n "$bad" ]; then valid=0; vnote="$vnote bad-log-line"; echo "$bad" >> "$OUT/$CN.hwc.log"; fi
    ncr=$(logcat -b crash -d | wc -l)
    [ "${ncr:-1}" -eq 0 ] || { valid=0; vnote="$vnote crash-buffer"; }
    gnow=$(gp gpu)
    if [ $mode = gpu ]; then
      [ "$gnow" = 2 ] || { valid=0; vnote="$vnote gpu-prop-left-2"; }
      grep -q 'gpu live: left' "$OUT/$CN.hwc.log" && { valid=0; vnote="$vnote gpu-live-left-in-window"; }
    else
      [ "$gnow" = 0 ] || { valid=0; vnote="$vnote gpu-prop-not-0"; }
    fi
    {
      echo "cell=$name seq=$seq mode=$mode boost=$boost valid=$valid"
      echo "note=${vnote# }"
      echo "t0_cs=$t0"; echo "t1_cs=$t1"; echo "reps=$n"; echo "replay_cs=${durs# }"
      echo "upd0=$uo0"; echo "upd1=$uo1"
      echo "pid_comp=$pC0/$pC1 pid_einkd=$pE0/$pE1 pid_sf=$pF0/$pF1 pid_sys=$pS0/$pS1"
      echo "ticks_comp=$kC0 $kC1"; echo "ticks_einkd=$kE0 $kE1"; echo "ticks_sf=$kF0 $kF1"; echo "ticks_sys=$kS0 $kS1"
      echo "charge0=$cc0"; echo "charge1=$cc1"; echo "level0=$lv0"; echo "level1=$lv1"
      echo "expected_idx=$exp"; echo "warmup=$warm"; echo "gpu_prop_end=$gnow"
    } > "$META"
    [ $valid = 1 ] || INVALID="$INVALID $CN"
    log "cell $CN valid=$valid note=[${vnote# }] updates=$((uo1 - uo0)) comp_ticks=$kC0->$kC1 level $lv0->$lv1"
  else
    {
      echo "cell=$name seq=$seq mode=$mode boost=$boost valid=0"; echo "note=${vnote# }"
      echo "t0_cs=0"; echo "t1_cs=0"; echo "reps=0"
    } > "$META"
    : > "$SAMP"
    INVALID="$INVALID $CN"
    log "cell $CN SKIPPED invalid: $vnote"
  fi
  CELLS_DONE=$((CELLS_DONE + 1))
  case $vnote in *not-armed*) echo x >> "$OUT/nonarm.cnt" ;; *) : > "$OUT/nonarm.cnt" ;; esac
  [ "$(wc -c < "$OUT/nonarm.cnt")" -lt 6 ] || fail_run "3 consecutive arming failures"
}

seq=0
for cell in $ORDER; do
  seq=$((seq + 1))
  run_cell $seq $cell
done
log "all cells finished"
exit 0
