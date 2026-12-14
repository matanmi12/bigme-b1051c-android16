#!/bin/bash
RD=$1; T=var3; export SNAP=0 VAR=3
$RD/arm.sh $RD arm_$T 2>&1 | grep -v Warning | grep -E "ARMED|selftest|self-test|verify|WATCHDOG|fused" | sort -u | cut -c1-300
[ -f $RD/arm_$T.watchdog ] && { echo ARM-WATCHDOG; exit 9; }
for c in b g; do $RD/cell.sh $RD $T $c 1 2>&1 | grep -v Warning || exit 8; [ -s $RD/abort.txt ] && exit 7; done
