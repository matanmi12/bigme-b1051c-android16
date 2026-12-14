#!/system/bin/sh
# usage: lab_win.sh playfile out   (root). writes out.win (start/end epoch + cpu ticks), out.isc (is_scrolling samples)
C=$(pidof android.hardware.graphics.composer@2.3-service); F=$(pidof surfaceflinger)
cpu(){ awk '{print $14+$15}' /proc/$1/stat; }
rm -f $2.isc; ( while [ ! -f $2.stop ]; do echo "$(date +%s.%N) $(getprop vendor.xrz.is_scrolling)" >> $2.isc; sleep 0.2; done ) &
SP=$!
c0=$(cpu $C); f0=$(cpu $F); t0=$(date +%s.%N)
/data/local/tmp/gs_play /dev/input/event5 $1
t1=$(date +%s.%N); c1=$(cpu $C); f1=$(cpu $F)
sleep ${3:-2.5}
touch $2.stop; wait $SP; rm -f $2.stop
echo "t0=$t0 t1=$t1 comp0=$c0 comp1=$c1 sf0=$f0 sf1=$f1 tck=$(getconf CLK_TCK)" > $2.win
