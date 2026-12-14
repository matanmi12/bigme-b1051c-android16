#!/bin/bash
S=<SERIAL>
echo "date $(date)"
adb -s $S shell 'su -c "
pidof android.hardware.graphics.composer@2.3-service
for k in gpu gpu_post gpu_modes gpu_snap gpu_var gpu_verify perf smooth scroll_wait_ms ct_snap opt; do echo \$k=\$(getprop vendor.debug.hwc.shim.\$k); done
for f in /sys/kernel/ged/hal/custom_boost_gpu_freq /sys/module/ged/parameters/gpu_cust_boost_freq /sys/kernel/ged/hal/current_freqency /sys/kernel/ged/hal/gpu_utilization; do echo \$f=\$(cat \$f); done
for z in /sys/class/thermal/thermal_zone*; do echo \$z \$(cat \$z/type) \$(cat \$z/temp); done
cat /data/adb/modules/*eink-compat*/module.prop
dumpsys battery | grep -E \"level|temperature\"
echo crash=\$(logcat -b crash -d | wc -l)
ls -l /data/local/tmp/gs_play /data/local/tmp/gs_vslow.txt /data/local/tmp/gs_drag15.txt /data/local/tmp/samp.sh
echo stayon=\$(settings get global stay_on_while_plugged_in) timeout=\$(settings get system screen_off_timeout)
dumpsys power | grep mWakefulness; dumpsys window | grep isKeyguardShowing
ls /data/tombstones | head
"'
