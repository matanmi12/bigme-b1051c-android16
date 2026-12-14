for p in persist.b1051c.gpu_block vendor.debug.hwc.shim.gpu persist.b1051c.gpu_boost vendor.debug.b1051c.gpu_cap; do echo $p=$(getprop $p); done
grep version /data/adb/modules/b1051c-eink-compat/module.prop
ls -d /data/adb/modules_update 2>&1
sha256sum /data/adb/modules/b1051c-eink-compat/bin/einkd
ps -A | grep -E "composer|einkd"
echo --- guard log; cat /data/adb/b1051c/einkd-guard.log 2>&1
echo --- tombstones; ls /data/tombstones > /data/local/tmp/tomb.after; diff /data/local/tmp/tomb.before /data/local/tmp/tomb.after && echo none-new
