S=<SERIAL>
a(){ adb -s $S shell "$@"; }
echo "== devices"; adb devices
echo "== id"; a su -c id
echo "== module.prop"; a su -c 'cat /data/adb/modules/b1051c-eink-compat/module.prop'
echo "== sha"; a su -c 'sha256sum /data/adb/modules/b1051c-eink-compat/bin/einkd /vendor/lib64/hw/hwcomposer.mtk_common.so'
echo "== composer pid"; a su -c 'pidof android.hardware.graphics.composer3-service.mediatek; ps -A | grep -i composer'
echo "== pkg"; a dumpsys package org.b1051c.einkctl | grep -E "versionName|versionCode"
echo "== props"; a su -c 'getprop | grep -E "vendor\.debug\.hwc\.shim\.|vendor\.debug\.b1051c\.|persist\.b1051c\.|vendor\.xrz\."' | sort
echo "== battery"; a dumpsys battery | grep -E "level|status"
echo "== crash"; a logcat -b crash -d | wc -l
echo "== tmp"; a ls -la /data/local/tmp
echo "== stay"; a settings get global stay_on_while_plugged_in
echo "== einkd"; a su -c 'ps -AZ | grep einkd'
echo "== clock"; a su -c 'cat /sys/kernel/ged/hal/custom_boost_gpu_freq /sys/kernel/ged/hal/current_freqency'
