#!/system/bin/sh
# usage: gl_win.sh playfile out   (root)
C=$(pidof android.hardware.graphics.composer@2.3-service); F=$(pidof surfaceflinger)
cpu(){ awk '{print $14+$15}' /proc/$1/stat; }
rm -f $2.isc $2.gpu
( while [ ! -f $2.stop ]; do echo "$(date +%s.%N) $(getprop vendor.xrz.is_scrolling)" >> $2.isc; sleep 0.2; done ) &
SP=$!
( while [ ! -f $2.stop ]; do echo "$(date +%s.%N) util=$(cat /sys/kernel/ged/hal/gpu_utilization 2>&1 | tr '\n' ' ') freq=$(cat /sys/kernel/ged/hal/current_freqency 2>&1 | tr '\n' ' ')" >> $2.gpu; sleep 0.5; done ) &
SG=$!
c0=$(cpu $C); f0=$(cpu $F); t0=$(date +%s.%N)
/data/local/tmp/gs_play /dev/input/event5 $1
t1=$(date +%s.%N); c1=$(cpu $C); f1=$(cpu $F)
sleep 2
touch $2.stop; wait $SP $SG; rm -f $2.stop
echo "t0=$t0 t1=$t1 comp0=$c0 comp1=$c1 sf0=$f0 sf1=$f1 tck=$(getconf CLK_TCK)" > $2.win
