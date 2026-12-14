#!/bin/bash
# host_sim.sh - run batt_run.sh on the Mac against stub commands and a fake /sys,/proc (fake clock), then analyze.py.
# usage: host_sim.sh [SHELL=dash] [--dry|--order "I A B C D"] ; checks restore, DONE, abort paths. No device involved.
KIT="$(cd "$(dirname "$0")" && pwd)"
SH=${SHELL_UNDER_TEST:-dash}
W=$(mktemp -d "${TMPDIR:-/tmp}/battsim.XXXX"); S=$W/dev
mkdir -p $S/alive $S/bin $S/props $S/settings $S/sys/class/power_supply/battery $S/sys/kernel/ged/hal $S/proc/101 $S/proc/102 $S/proc/103 $S/proc/104 $S/base $S/out
B=$S/sys/class/power_supply/battery
echo 37 > $S/sys/kernel/ged/hal/custom_boost_gpu_freq; echo "37 385000" > $S/sys/kernel/ged/hal/current_freqency
echo -1116900 > $B/current_now; echo 4059000 > $B/voltage_now; echo Discharging > $B/status; echo 85 > $B/capacity; echo 2504100 > $B/charge_counter
echo "1000.00 5000.00" > $S/proc/uptime
for p in 101 102 103 104; do echo "$p (x) S 1 1 1 0 -1 0 1 0 0 0 100 50 0 0 0" > $S/proc/$p/stat; done
echo 5 > $S/order; echo 0 > $S/ticks
echo -n 0 > $S/props/vendor.debug.hwc.shim.gpu; echo -n 1 > $S/props/persist.b1051c.gpu_block; echo -n -1 > $S/props/persist.b1051c.gpu_boost
echo -n 1 > $S/props/vendor.debug.hwc.shim.gpu_modes
echo 60000 > $S/settings/screen_off_timeout; echo 1 > $S/settings/screen_brightness_mode; echo 120 > $S/settings/screen_brightness
touch $S/event5 $S/base/gs_drag15.txt
cat > $S/bin/_env <<EOT
S=$S
EOT
w() { cat > $S/bin/$1; chmod +x $S/bin/$1; }
w id <<'EOT'
#!/bin/sh
echo 0
EOT
w getprop <<'EOT'
#!/bin/sh
. $(dirname $0)/_env
if [ -z "$1" ]; then for f in $S/props/*; do echo "[$(basename $f)]: [$(cat $f)]"; done; else cat $S/props/$1 2>/dev/null; echo; fi | sed '/^$/d' 
[ -n "$1" ] && [ ! -f $S/props/$1 ] && echo
exit 0
EOT
w setprop <<'EOT'
#!/bin/sh
. $(dirname $0)/_env
printf '%s' "$2" > $S/props/$1
if [ "$1" = vendor.debug.hwc.shim.gpu ] && [ "$2" = 0 ] && [ -f $S/armed ]; then rm $S/armed; echo "I hwcshim : gpu live: left (next commit)" >> $S/logcat.txt; fi
exit 0
EOT
w settings <<'EOT'
#!/bin/sh
. $(dirname $0)/_env
case $1 in get) cat $S/settings/$3 2>/dev/null || echo null ;; put) echo "$4" > $S/settings/$3 ;; delete) rm -f $S/settings/$3 ;; esac
EOT
w dumpsys <<'EOT'
#!/bin/sh
. $(dirname $0)/_env
case $1 in
 battery) if [ "$(cat $S/sys/class/power_supply/battery/status)" = Discharging ]; then echo "  AC powered: false"; echo "  status: 3"; else echo "  AC powered: true"; echo "  status: 2"; fi ;;
 power) echo mWakefulness=Awake ;;
 window) echo isKeyguardShowing=false ;;
esac
EOT
w input <<'EOT'
#!/bin/sh
exit 0
EOT
w am <<'EOT'
#!/bin/sh
. $(dirname $0)/_env
if [ "$(cat $S/props/vendor.debug.hwc.shim.gpu 2>/dev/null)" = 2 ] && [ ! -f $S/armed ] && [ -z "$NOARM" ]; then
  [ -f $S/armpass ] && { touch $S/armed; echo "I hwcshim : gpu live: ARMED after 3 validated self-tests: var=2 (asked 2)" >> $S/logcat.txt; } || touch $S/armpass
fi
exit 0
EOT
w logcat <<'EOT'
#!/bin/sh
. $(dirname $0)/_env
for a in "$@"; do case $a in -c) : > $S/logcat.txt; exit 0 ;; crash) exit 0 ;; esac; done
cat $S/logcat.txt 2>/dev/null
EOT
w dmesg <<'EOT'
#!/bin/sh
. $(dirname $0)/_env
echo "[ 5365.442527] (0)[1535:OverlayEngine_0]update image:order=$(cat $S/order),panel=33,mode=0xb4(map=0x84)"
EOT
w pidof <<'EOT'
#!/bin/sh
. $(dirname $0)/_env
case $1 in android.hardware.graphics.composer@2.3-service) cat $S/composer_pid 2>/dev/null || echo 101 ;; einkd) echo 102 ;; surfaceflinger) echo 103 ;; system_server) echo 104 ;; esac
EOT
w sleep <<'EOT'
#!/bin/sh
. $(dirname $0)/_env
f=$S/proc/uptime
u=$(cut -d' ' -f1 $f); n=$(awk -v a="$u" -v b="$1" 'BEGIN{printf "%.2f", a+b}')
echo "$n 0.0" > $f.$$ && mv $f.$$ $f
/bin/sleep 0.01
EOT
w uname <<'EOT'
#!/bin/sh
echo hostsim
EOT
# gs_play: 16.2 s of fake time; during it the node follows einkd's rule (gpu==2 and boost>=0)
cat > $S/base/gs_play <<'EOT'
#!/bin/sh
S=$(dirname $(dirname $0))/dev; S=$(cd "$(dirname "$0")/.." && pwd)
g=$(cat $S/props/vendor.debug.hwc.shim.gpu); b=$(cat $S/props/persist.b1051c.gpu_boost)
[ "$g" = 2 ] && [ "$b" -ge 0 ] && echo $b > $S/sys/kernel/ged/hal/custom_boost_gpu_freq
[ -n "$NOCLOCK" ] && echo 37 > $S/sys/kernel/ged/hal/custom_boost_gpu_freq
mkdir -p $S/alive/$$; c=$(cat $S/calls 2>/dev/null || echo 0); c=$((c+1)); echo $c > $S/calls
[ "$c" = "$CHANGE_COMPOSER_AT" ] && echo 777 > $S/composer_pid
[ "$c" = "$CHARGE_AT" ] && echo Charging > $S/sys/class/power_supply/battery/status
[ "$c" = "$SELFTERM_AT" ] && kill -TERM $PPID
 n=$(cat $S/order); echo $((n + 400)) > $S/order
t=$(cat $S/ticks); echo $((t + 1)) > $S/ticks; k=$(cat $S/ticks)
echo "101 (x) S 1 1 1 0 -1 0 1 0 0 0 $((100 + k * 300)) 50 0 0 0" > $S/proc/101/stat
for i in 1 2 3; do /bin/sleep 0.2; done
u=$(cut -d' ' -f1 $S/proc/uptime); echo "$(awk -v a=$u 'BEGIN{printf "%.2f", a+16.2}') 0.0" > $S/proc/uptime.tmp && mv $S/proc/uptime.tmp $S/proc/uptime
echo 37 > $S/sys/kernel/ged/hal/custom_boost_gpu_freq; rmdir $S/alive/$$
EOT
chmod +x $S/base/gs_play
# gs_play lives in base/, S computed from dirname: base is $S/base -> S=$S
export PATH=$S/bin:$PATH SYS=$S/sys PROCD=$S/proc ALIVE=$S/alive BASE=$S/base DEV=$S/event5
sed -i.bak 's#^S=\$(dirname.*; S=#S=#' $S/base/gs_play
echo "sim dir $W  (shell: $SH)"
echo "== run: $*"
env CHANGE_COMPOSER_AT=$CHANGE_COMPOSER_AT CHARGE_AT=$CHARGE_AT SELFTERM_AT=$SELFTERM_AT PATH=$PATH SYS=$SYS PROCD=$PROCD ALIVE=$ALIVE BASE=$BASE DEV=$DEV $SH $KIT/batt_run.sh --out $S/out "$@"
echo "exit=$?"
echo "== DONE: $(cat $S/out/DONE)"
echo "== final props: gpu=$(cat $S/props/vendor.debug.hwc.shim.gpu) boost=$(cat $S/props/persist.b1051c.gpu_boost) block=$(cat $S/props/persist.b1051c.gpu_block) modes=$(cat $S/props/vendor.debug.hwc.shim.gpu_modes) timeout=$(cat $S/settings/screen_off_timeout) bmode=$(cat $S/settings/screen_brightness_mode)"
echo "== run.log tail"; tail -n 12 $S/out/run.log
ls $S/out | head -30
python3 -I $KIT/analyze.py $S/out | tail -n 22
echo "sim dir kept: $W"
