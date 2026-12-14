#!/system/bin/sh
# usage: samp.sh out  (root) ; runs until out.stop exists; GPU freq/util every 0.5 s
rm -f $1.gpu $1.stop
while [ ! -f $1.stop ]; do echo "$(date +%s.%N) util=$(cat /sys/kernel/ged/hal/gpu_utilization 2>&1 | tr '\n' ' ') freq=$(cat /sys/kernel/ged/hal/current_freqency 2>&1 | tr '\n' ' ')" >> $1.gpu; sleep 0.5; done
