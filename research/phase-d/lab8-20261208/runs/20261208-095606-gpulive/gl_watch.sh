#!/bin/bash
# watchdog: if bad pattern appears in the cell log, set gpu 0
R=$(cat /private/tmp/claude-501/s/497387657035/scratchpad/gl_dir); n=$1
while :; do
  if grep -q -E 'DISABLED|MISMATCH|self-test evidence|GROSS|kernel-reject|ret=-1|unusable|no dma-buf fd|Fatal signal|AHardwareBuffer_lock fail' $R/$n.log 2>/dev/null; then
    adb -s <SERIAL> shell 'su -c "setprop vendor.debug.hwc.shim.gpu 0"'; echo "WATCHDOG TRIPPED $(date +%T)" > $R/$n.watchdog; exit 0; fi
  [ -f $R/$n.wdstop ] && exit 0; sleep 0.4; done
