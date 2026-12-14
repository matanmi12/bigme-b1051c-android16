#!/system/bin/sh
# lab_samp.sh out : sample GPU every ~200ms until out.stop exists
G=/sys/kernel/ged/hal
while [ ! -f $1.stop ]; do echo "$(date +%s.%N) f=$(cat $G/current_freqency) u=$(cat $G/gpu_utilization) $(grep g_power_count /proc/gpufreq/gpufreq_var_dump)" >> $1; sleep 0.2; done
