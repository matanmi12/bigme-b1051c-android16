#!/bin/bash
S=<SERIAL>; D="adb -s $S shell"
if $D "dumpsys power | grep -q 'mWakefulness=Awake'" && ! $D "dumpsys window | grep -q 'isKeyguardShowing=true'"; then :; else
$D "input keyevent KEYCODE_WAKEUP; sleep 2; input keyevent 82; sleep 1; input swipe 1500 1500 1500 300 200; sleep 2"; fi
