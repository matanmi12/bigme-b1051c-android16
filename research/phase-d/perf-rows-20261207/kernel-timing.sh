#!/bin/bash
# kernel-timing.sh - where do the ~9.6 ms of the kernel e-ink ioctl per commit go?  NOT RUN by its author.
# Default = READ-ONLY probe. Writes (print level, ftrace) happen only with --enable and are restored on exit.
# No partition writes, no reboot.
#
# usage: kernel-timing.sh [-s SERIAL] [--enable] [-t SECONDS] [-o OUTDIR]
#
# EVIDENCE (offline: work/donor/kernel-stock-strings/{stock-eink-strings.txt,kfacts.json}, driver "v5.03_20260301",
# Linux 4.19.191 per kfacts.json banner; research/phase-d/stock-bigme-display-stack.md):
#  - debugfs dir /sys/kernel/debug/eink_debug (strings "eink_debug", "create_eink_debug_fs"; boot log
#    "create_eink_debug_fs: create eink debug file system"; init.eink.rc mounts debugfs and chmods it 0777 on stock).
#    ~23 nodes per notes; names known: anti_flicker, anti_alias, clean_a2, global_dither, saturation, contrast,
#    brightness, global_mode, manual_refresh, vcom, waveform, machine_waveform (waveform ones are big: never cat'ed here).
#  - Timing messages already in the driver (printk, level char "1" before %s in the strings dump):
#      "order=%d, call eink regal function, take %d ms", "order=%d, do effect process, select_mode(%d ms), map(%d ms),
#      dither(%d ms)", "dither type=%d, area=..., take %dms", "dither(%d) take %d ms, timeout=%d",
#      "pre-process regal take %dms", "eink clean ... take %d ms", "set saturation to %d, area..., take %d ms".
#    So the READ-ONLY phase may already show them in dmesg during a drag (they are printed from the commit path, ASSUMED
#    unconditional or gated by the print level below).
#  - Verbosity: "set eink print level = %d" / "set eink save level = %d" (functions set_eink_print_level,
#    set_eink_save_level). The debugfs node name is NOT in the strings dump: this script looks for a node whose
#    name contains "print" and only then writes it (value PRINT_LEVEL, default 1; the meaning of the numbers is UNKNOWN,
#    assumed higher = more output). Never touches the "save" level (it writes bitmaps to storage).
#  - Functions for ftrace (symbols in the kernel strings): drm_eink_update_ioctl (the commit ioctl),
#    eink_update_crtc, eink_update_plane, eink_pre_process, eink_regal_process, eink_color_enhance_process,
#    dither_process, eink_pixel_process_thread, eink_wait_for_complete, mtk_eink_wait_frame_done,
#    drm_eink_wait_vsync_ioctl. function_graph on drm_eink_update_ioctl gives the whole ioctl duration (+ children at depth 3).
#  - ftrace availability on this 4.19 Android kernel is UNKNOWN: no CONFIG_FTRACE hint in the offline strings. The probe
#    checks /proc/config.gz, tracing/available_tracers and available_filter_functions; --enable stops if function_graph
#    or the function is missing.
set -u
SER=""; EN=0; SECS=10; OUT=""; PRINT_LEVEL=${PRINT_LEVEL:-1}
while [ $# -gt 0 ]; do case $1 in -s) SER=$2; shift;; --enable) EN=1;; -t) SECS=$2; shift;; -o) OUT=$2; shift;; *) echo "bad arg $1"; exit 2;; esac; shift; done
HERE="$(cd "$(dirname "$0")" && pwd)"; OUT="${OUT:-$HERE/runs/kernel-$(date +%Y%m%d-%H%M%S)}"; mkdir -p "$OUT"
ADB=(adb); [ -n "$SER" ] && ADB=(adb -s "$SER")
SU() { local b; b=$(printf '%s' "$*" | base64 | tr -d '\n'); "${ADB[@]}" shell "su -c 'echo $b | base64 -d | sh'" | tr -d '\r'; }   # quoting-proof root shell
D=/sys/kernel/debug; ED=$D/eink_debug; TR=$D/tracing
{
echo "## kernel"; SU "uname -a; cat /proc/sys/kernel/printk"
echo "## debugfs mounted?"; SU "mount | grep -c debugfs; ls -ld $D"
echo "## $ED nodes (name, mode, first 80 bytes of small nodes)"
for n in $(SU "ls $ED 2>/dev/null"); do
  case $n in waveform*|machine_waveform*) echo "$n (skipped, large)"; continue;; esac
  echo "$n: $(SU "ls -l $ED/$n | cut -c1-10; head -c 80 $ED/$n 2>/dev/null | tr '\n' ' '")"; done
echo "## driver timing lines already in dmesg: $(SU 'dmesg | grep -cE "take [0-9]+ ?ms"')"
SU 'dmesg | grep -E "take [0-9]+ ?ms|select_mode" | tail -5'
echo "## kernel config hints"; SU "zcat /proc/config.gz 2>/dev/null | grep -E 'CONFIG_(FTRACE|FUNCTION_GRAPH_TRACER|DEBUG_FS|DYNAMIC_FTRACE|KPROBES|TRACING)=' || echo 'no /proc/config.gz'"
echo "## tracing"; SU "ls -d $TR 2>&1; cat $TR/available_tracers 2>&1; cat $TR/current_tracer $TR/tracing_on $TR/max_graph_depth 2>&1"
for f in drm_eink_update_ioctl eink_pre_process eink_regal_process dither_process eink_wait_for_complete mtk_eink_wait_frame_done; do
  echo "filter fn $f: $(SU "grep -c -w $f $TR/available_filter_functions 2>&1")"; done
} 2>&1 | tee "$OUT/probe.txt"
[ $EN -eq 1 ] || { echo; echo "read-only probe done ($OUT/probe.txt). Re-run with --enable for the timed window."; exit 0; }

# ---------------- --enable: save, change, window, restore ----------------
PN=$(SU "ls $ED | grep -i print | head -1")
SAVED_PL=""; [ -n "$PN" ] && SAVED_PL=$(SU "cat $ED/$PN")
SAVED_TR=$(SU "cat $TR/current_tracer 2>/dev/null"); SAVED_ON=$(SU "cat $TR/tracing_on 2>/dev/null"); SAVED_DEPTH=$(SU "cat $TR/max_graph_depth 2>/dev/null")
SAVED_SGF=$(SU "cat $TR/set_graph_function 2>/dev/null | grep -v '^#' | tr '\n' ' '")
restore() {
  echo "restoring..."
  SU "echo 0 > $TR/tracing_on; echo nop > $TR/current_tracer; echo > $TR/set_graph_function; echo '${SAVED_DEPTH:-0}' > $TR/max_graph_depth; echo > $TR/trace" 2>/dev/null
  [ -n "$SAVED_TR" ] && [ "$SAVED_TR" != nop ] && SU "echo $SAVED_TR > $TR/current_tracer"
  [ -n "$SAVED_SGF" ] && SU "for f in $SAVED_SGF; do echo \$f >> $TR/set_graph_function; done"
  [ -n "$SAVED_ON" ] && SU "echo $SAVED_ON > $TR/tracing_on"
  [ -n "$PN" ] && [ -n "$SAVED_PL" ] && SU "echo $SAVED_PL > $ED/$PN"
  echo "restored: tracer=$(SU "cat $TR/current_tracer") on=$(SU "cat $TR/tracing_on") print=$( [ -n "$PN" ] && SU "cat $ED/$PN")"
}
trap restore EXIT
T0=$(SU "cut -d' ' -f1 /proc/uptime")
if [ -n "$PN" ]; then echo "print level node: $PN (was $SAVED_PL) -> $PRINT_LEVEL"; SU "echo $PRINT_LEVEL > $ED/$PN"; else echo "no print-level node found: dmesg only shows what the driver prints by default"; fi
HAVE_FG=$(SU "grep -c function_graph $TR/available_tracers 2>/dev/null"); HAVE_FN=$(SU "grep -c -w drm_eink_update_ioctl $TR/available_filter_functions 2>/dev/null")
if [ "${HAVE_FG:-0}" -gt 0 ] && [ "${HAVE_FN:-0}" -gt 0 ]; then
  SU "echo 0 > $TR/tracing_on; echo > $TR/trace; echo drm_eink_update_ioctl > $TR/set_graph_function; echo 3 > $TR/max_graph_depth; echo function_graph > $TR/current_tracer"
else echo "function_graph or drm_eink_update_ioctl not available: dmesg timing lines only"; fi
echo ">>> DRAG ON THE SETTINGS PANE (x=1500) BY HAND for ${SECS}s, starting NOW (or run capture.sh -d sendevent in another shell)"
[ "${HAVE_FG:-0}" -gt 0 ] && SU "echo 1 > $TR/tracing_on"; sleep "$SECS"; [ "${HAVE_FG:-0}" -gt 0 ] && SU "echo 0 > $TR/tracing_on"
SU "dmesg" | awk -v t0="$T0" '{ if (match($0, /\[ *[0-9.]+\]/)) { t = substr($0, RSTART + 1, RLENGTH - 2) + 0; if (t >= t0) print } }' > "$OUT/dmesg-window.txt"
SU "head -c 8000000 $TR/trace" > "$OUT/trace.txt" 2>/dev/null
echo "dmesg lines: $(wc -l < "$OUT/dmesg-window.txt") ('take N ms': $(grep -cE 'take [0-9]+ ?ms' "$OUT/dmesg-window.txt")), trace bytes: $(wc -c < "$OUT/trace.txt")"
