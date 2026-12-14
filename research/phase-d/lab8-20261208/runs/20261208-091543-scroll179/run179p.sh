#!/bin/zsh
# usage: run179.sh <label> <scrollval>
D=$(cat /private/tmp/claude-501/s/497387657035/scratchpad/cur_dir); L=$1; V=$2
a(){ adb -s <SERIAL> "$@"; }
a shell "su -c 'setprop vendor.debug.hwc.shim.scroll $V; setprop vendor.debug.hwc.shim.perf ${3:-2}'"
a shell 'su -c "getprop vendor.debug.hwc.shim.scroll; getprop vendor.debug.hwc.shim.perf; getprop vendor.xrz.global_refresh_mode"' | tr '\n' ' ' > $D/$L.props
a shell 'input keyevent 82' ; sleep 1
a logcat -c
a logcat -b all -v epoch > $D/$L.full.log &
LP=$!
sleep 1
a shell 'su -c "dmesg -c >/dev/null 2>&1; echo 1 > /dev/null"'
a shell 'su -c "sh -c \"( while [ ! -f /data/local/tmp/isc.stop ]; do echo \\\$(date +%s.%N) \\\$(getprop vendor.xrz.is_scrolling); done > /data/local/tmp/isc.txt ) & S=\\\$!; /data/local/tmp/gs_play /dev/input/event5 /data/local/tmp/gs_a.txt; sleep 2; touch /data/local/tmp/isc.stop; wait \\\$S; rm -f /data/local/tmp/isc.stop\""'
sleep 1
kill $LP
a pull /data/local/tmp/isc.txt $D/$L.isc >/dev/null
a shell 'su -c "dmesg"' > $D/$L.dmesg.txt
a shell 'su -c "rm -f /data/local/tmp/isc.txt"'
a shell 'su -c "setprop vendor.debug.hwc.shim.perf 0"'
