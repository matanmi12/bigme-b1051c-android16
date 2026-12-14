#!/bin/bash
# usage: drag_samp.sh <rundir> <name> : one live drag with GPU freq sampling, no perf
RD=$1; N=$2; S=<SERIAL>; D="adb -s $S shell"
"$(dirname "$0")/wake.sh"
$D "input keyevent KEYCODE_HOME; sleep 1; am start -n com.android.settings/.Settings >/dev/null; sleep 2.5"
$D "su -c 'sh /data/local/tmp/samp.sh /data/local/tmp/sp_$N'" & sp=$!
sleep 1
$D "su -c '/data/local/tmp/gs_play /dev/input/event5 /data/local/tmp/gs_drag15.txt'"; sleep 1
$D "su -c 'touch /data/local/tmp/sp_$N.stop'"; wait $sp
$D "cat /data/local/tmp/sp_$N.gpu" | tr -d '\r' > $RD/$N.gpu; $D "su -c 'rm -f /data/local/tmp/sp_$N.*'"
python3 - $RD/$N.gpu <<'PY'
import re,sys,collections
fr=collections.Counter();u=[]
for l in open(sys.argv[1]):
    m=re.search(r'util=(\d+) .*freq=(\d+) (\d+)',l)
    if m: fr[m[3]]+=1;u.append(int(m[1]))
print(sys.argv[1].split('/')[-1],dict(fr),'util max',max(u),'avg',round(sum(u)/len(u),1))
PY
