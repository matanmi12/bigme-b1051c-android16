#!/bin/bash
# run.sh - GPU shadow capture for the test module b1051c-eink-compat 0.1.61-gpushadow. NOT run by its author.
# Preconditions: the TEST module is installed, the tablet was rebooted and is unlocked. The knob is NEVER set at boot;
# this script sets it at run time as root and sets it back to 0 at the end (the composer is never restarted).
#
# usage: run.sh -s SERIAL [-v VAR] [-t SECONDS] [-c CMP] [-e EVERY] [-o OUTDIR]
#   -v  gpu_var: 0 nearest (must match the CPU exactly), 1 hardware trilinear, 2 tetra     (default 0)
#   -t  seconds to record while YOU (or another script) generate screen updates            (default 30)
#   -c  gpu_cmp: compare with the CPU frame every Nth GPU frame                            (default: leave as is, shim default 30)
#   -e  gpu_every: GPU pass on every Nth colour commit                                     (default: leave as is, shim default 1)
# Run it once per variant (-v 0, -v 1, -v 2). Page turns / scrolls / app switches are the updates that matter.
set -u
SER=""; VAR=0; SECS=30; CMP=""; EVERY=""; OUT=""
while getopts "s:v:t:c:e:o:" o; do case $o in s) SER=$OPTARG;; v) VAR=$OPTARG;; t) SECS=$OPTARG;; c) CMP=$OPTARG;; e) EVERY=$OPTARG;; o) OUT=$OPTARG;; *) exit 2;; esac; done
[ -n "$SER" ] || { echo "usage: $0 -s SERIAL [-v VAR] [-t SECONDS] [-c CMP] [-e EVERY] [-o OUTDIR]" >&2; exit 2; }
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${OUT:-$HERE/runs/$(date +%Y%m%d-%H%M%S)-var$VAR}"; mkdir -p "$OUT"
ADB=(adb -s "$SER")
A()  { "${ADB[@]}" shell "$@" | tr -d '\r'; }
SU() { local b; b=$(printf '%s' "$*" | base64 | tr -d '\n'); "${ADB[@]}" shell "su -c 'echo $b | base64 -d | sh'" | tr -d '\r'; }   # quoting-proof root shell
P=vendor.debug.hwc.shim
getp() { A getprop "$1"; }
PREV_GPU=$(getp $P.gpu); PREV_GPU=${PREV_GPU:-0}
PREV_VAR=$(getp $P.gpu_var); PREV_VAR=${PREV_VAR:-0}
PREV_PERF=$(getp $P.perf); PREV_PERF=${PREV_PERF:-0}
PREV_CMP=$(getp $P.gpu_cmp); PREV_EVERY=$(getp $P.gpu_every)
composer_pid() { A "pidof android.hardware.graphics.composer@2.3-service 2>/dev/null || pgrep -f composer@2"; }
restore() {
  # gpu back to 0 FIRST: the shim then stops submitting and flushes its image cache on the next colour commit
  SU "setprop $P.gpu 0; setprop $P.gpu_var $PREV_VAR; setprop $P.perf $PREV_PERF; setprop $P.gpu_cmp '$PREV_CMP'; setprop $P.gpu_every '$PREV_EVERY'" >/dev/null 2>&1
  echo "restored: gpu=0 (was $PREV_GPU) gpu_var=$PREV_VAR perf=$PREV_PERF"
}
trap restore EXIT
MODVER=$(SU 'grep -E "^version" /data/adb/modules/b1051c-eink-compat/module.prop')
case "$MODVER" in *gpushadow*) ;; *) echo "WARNING: installed module is '$MODVER', not 0.1.61-gpushadow (the knobs do nothing on other builds)" >&2;; esac
PID0=$(composer_pid)
{ echo "date $(date)"; echo "module $MODVER"; echo "composer_pid_before $PID0"; echo "gpu_var $VAR secs $SECS cmp ${CMP:-default} every ${EVERY:-default}"
  for p in vendor.xrz.global_refresh_mode vendor.debug.hwc.shim.pixel_interp vendor.debug.hwc.shim.smooth vendor.debug.hwc.shim.text \
           vendor.debug.hwc.shim.vivid_fast vendor.debug.hwc.shim.color_threads; do echo "$p=$(getp $p)"; done; } > "$OUT/meta.txt"

SU "setprop $P.perf 2; setprop $P.gpu_var $VAR"
[ -n "$CMP" ] && SU "setprop $P.gpu_cmp $CMP"
[ -n "$EVERY" ] && SU "setprop $P.gpu_every $EVERY"
A "logcat -c"
SU "setprop $P.gpu 1"
echo ">>> gpu=1 var=$VAR for ${SECS}s: generate screen updates now (page turns, scrolling, app switches)"
sleep "$SECS"
SU "setprop $P.gpu 0"
sleep 3     # a couple of commits so the shim sees the knob at 0 and flushes (log line "knob off")
"${ADB[@]}" logcat -d -v threadtime 2>/dev/null | tr -d '\r' | grep -E 'hwcshim' > "$OUT/shim.log"
PID1=$(composer_pid); echo "composer_pid_after $PID1" >> "$OUT/meta.txt"
[ "$PID0" = "$PID1" ] || echo "!!! COMPOSER PID CHANGED ($PID0 -> $PID1): the composer died during the run; check 'logcat -b crash' and tombstones, report it." | tee -a "$OUT/meta.txt"
echo; echo "== init / state lines"; grep -E 'gpu shadow:' "$OUT/shim.log" | sed 's/^/  /'
echo "== summaries (every 60 GPU frames)"; grep -E 'gpu summary' "$OUT/shim.log" | sed 's/^/  /' | tail -20
echo "== comparisons"; grep -E 'gpu cmp:' "$OUT/shim.log" | sed 's/^/  /' | tail -20
echo "== per-commit (perf1-gpu), last 10"; grep -E 'perf1-gpu' "$OUT/shim.log" | tail -10 | sed 's/^/  /'
echo "== errors / DISABLED"; grep -E 'DISABLED|gpu shadow.*(fail|error)|E hwcshim' "$OUT/shim.log" | sed 's/^/  /' | tail -10
echo "full log: $OUT/shim.log (meta: $OUT/meta.txt)"
