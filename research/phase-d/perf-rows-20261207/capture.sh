#!/bin/bash
# capture.sh - perf1 capture for the perfrows test module (b1051c-eink-compat 0.1.61-perfrows).
# Run ONLY with the tablet connected, the TEST module installed and the tablet rebooted. Not run by its author.
#
# usage: capture.sh [-s SERIAL] [-d manual|swipe|sendevent|helper] [-t SECONDS] [-o OUTDIR]
#   -d manual     operator drags by hand (default; real touch, einkd sees it)            -> label "manual"
#   -d sendevent  raw evdev drag written with toolbox `sendevent` as root (real touch path, ASSUMED to work:
#                 protocol A, no BTN_TOUCH; check is_scrolling=1 in the meta file)        -> label "sendevent"
#   -d helper     the project's /data/local/tmp/{drag,dragup} helpers; their argument syntax is not in the repo,
#                 so give the command: HELPER_DOWN='su -c "/data/local/tmp/drag ..."' HELPER_UP='...'   -> label "helper"
#   -d swipe      `input swipe` (BYPASSES einkd scroll detection: is_scrolling stays 0; for comparison only)
#
# Knob perf: hwcshim reads vendor.debug.hwc.shim.perf on every commit (refresh_knobs), so the perf1 line (with the new
# rows=/copied=/ts_*_us fields) works when set at runtime (source: perf_commit, hook_mtk_commit `pf = g_perf != 0`;
# also how research/phase-c/20261128-fps-budget/s1_driver.sh did it). The GOT hooks that fill cmp=/cpy=/fence= are
# installed only if the prop was non-zero when the composer started (shim_open: g_perf_hooks, "latched"). Those three
# fields are NOT needed for the rows-vs-colour fit; they stay 0 here. To get them, set the prop before the composer
# starts (manual step: setprop + composer restart as in IMPLEMENTATION.md; not done by this script on purpose).
set -u
SER=""; MODE=manual; SECS=10; OUT=""
while getopts "s:d:t:o:" o; do case $o in s) SER=$OPTARG;; d) MODE=$OPTARG;; t) SECS=$OPTARG;; o) OUT=$OPTARG;; *) exit 2;; esac; done
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${OUT:-$HERE/runs/$(date +%Y%m%d-%H%M%S)-$MODE}"; mkdir -p "$OUT"
ADB=(adb); [ -n "$SER" ] && ADB=(adb -s "$SER")
A()  { "${ADB[@]}" shell "$@"; }
SU() { local b; b=$(printf '%s' "$*" | base64 | tr -d '\n'); "${ADB[@]}" shell "su -c 'echo $b | base64 -d | sh'" | tr -d '\r'; }   # quoting-proof root shell
PERF=vendor.debug.hwc.shim.perf
PREV=$(A getprop $PERF | tr -d '\r'); PREV=${PREV:-0}
restore() { SU "setprop $PERF $PREV" >/dev/null 2>&1; A "rm -f /data/local/tmp/pr_drag.sh" >/dev/null 2>&1; echo "perf restored to $PREV"; }
trap restore EXIT
{ echo "date $(date)"; echo "drag_mode $MODE"; echo "prev_perf $PREV"
  echo "module $(SU 'grep -E "^version" /data/adb/modules/b1051c-eink-compat/module.prop' | tr -d '\r')"
  for p in vendor.xrz.global_refresh_mode vendor.debug.hwc.shim.color_threads vendor.debug.hwc.shim.pixel_interp \
           vendor.debug.hwc.shim.vivid_fast vendor.debug.hwc.shim.text vendor.debug.hwc.shim.smooth vendor.debug.hwc.shim.scroll_clean; do
    echo "$p=$(A getprop $p | tr -d '\r')"; done; } > "$OUT/meta.txt"
SU "setprop $PERF 2"; sleep 1

# ---- raw evdev drag (touch = pt_mt, protocol A, raw x = logical y, raw y = 1859 - logical x; wave-4 notes) ----
TOUCH_NODE() { A "awk '/pt_mt/{f=1} f&&/Handlers/{print \$NF; exit}' /proc/bus/input/devices" | tr -d '\r' | grep -o 'event[0-9]*' | head -1; }
mk_drag() { # x y_from y_to  -> writes /data/local/tmp/pr_drag.sh (one stroke down, one back, repeated until SECS)
  local x=$1 y0=$2 y1=$3 dev; dev=/dev/input/$(TOUCH_NODE); local ry=$((1859 - x)) f="$OUT/pr_drag.sh"
  { echo "E() { sendevent $dev \$1 \$2 \$3; }"
    echo "end=\$(( \$(date +%s) + $SECS ))"
    echo "stroke() { # y_from y_to"
    echo "  i=0; while [ \$i -le 40 ]; do y=\$(( \$1 + (\$2 - \$1) * i / 40 )); E 3 53 \$y; E 3 54 $ry; E 0 2 0; E 0 0 0; i=\$((i+1)); done"
    echo "  E 0 2 0; E 0 0 0; }   # empty frame = finger up"
    echo "while [ \$(date +%s) -lt \$end ]; do stroke $y0 $y1; stroke $y1 $y0; done"; } > "$f"
  "${ADB[@]}" push "$f" /data/local/tmp/pr_drag.sh >/dev/null
}
do_drag() { # x y_from y_to
  case $MODE in
    manual) echo "   -> drag by hand NOW for ${SECS}s ($1 is the pane x; Settings pane at x=1500)"; sleep "$SECS";;
    swipe) A "end=\$((\$(date +%s)+$SECS)); while [ \$(date +%s) -lt \$end ]; do input swipe $1 $2 $1 $3 1500; input swipe $1 $3 $1 $2 1500; done";;
    sendevent) mk_drag "$@"; ( sleep 3; echo "is_scrolling@3s=$(A getprop vendor.xrz.is_scrolling | tr -d '\r')" >> "$OUT/meta.txt" ) &
               SU "sh /data/local/tmp/pr_drag.sh"; wait;;
    helper) echo "   -> running HELPER_DOWN / HELPER_UP"; eval "${HELPER_DOWN:?set HELPER_DOWN}"; eval "${HELPER_UP:?set HELPER_UP}";;
  esac
}

scenario() { # name, prompt, action...
  local name=$1 prompt=$2; shift 2
  echo; echo "=== $name: $prompt"; read -r -p "   ready? press Enter to record ${SECS}s " _
  "${ADB[@]}" logcat -c; "${ADB[@]}" logcat -v threadtime -s hwcshim:I > "$OUT/$name.log" & local lp=$!
  sleep 1; local t0; t0=$(date +%s)
  if [ $# -gt 0 ]; then "$@"; else sleep "$SECS"; fi
  sleep 1; kill $lp 2>/dev/null; wait $lp 2>/dev/null
  echo "$name drag_mode=$MODE secs=$(( $(date +%s) - t0 )) perf1_lines=$(grep -c 'perf1 ' "$OUT/$name.log")" | tee -a "$OUT/meta.txt"
}

echo "Open Settings (Hebrew RTL layout) on a scrolling page first; keep the tablet awake."
scenario 1_drag_fullpane   "full-pane drag in Settings, pane at x=1500" do_drag 1500 1900 700
scenario 2_drag_short      "short drag, small region (about 250 px, same pane)" do_drag 1500 1300 1050
scenario 3_typing          "focus a text field (e.g. Settings search), then TYPE on the keyboard for the whole window"
scenario 4_static_cursor   "focus a text field, do not type: static screen with a blinking cursor"
scenario 5_page_turn       "open a book / reader and TURN PAGES by hand every ~2 s"
echo; echo "done: $OUT  (next: python3 -I $HERE/analyze.py $OUT/*.log)"
