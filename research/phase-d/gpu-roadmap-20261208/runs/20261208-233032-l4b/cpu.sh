#!/bin/bash
RD=$1; S=<SERIAL>
adb -s $S shell "su -c 'setprop vendor.debug.hwc.shim.gpu 0; setprop vendor.debug.hwc.shim.gpu_post 0; setprop vendor.debug.hwc.shim.gpu_modes 0; setprop vendor.debug.hwc.shim.smooth 2'"
for c in b c g; do for r in 1 2 3; do $RD/cell.sh $RD cpu $c $r 2>&1 | grep -v Warning || exit 8; [ -s $RD/abort.txt ] && exit 7; done; done
