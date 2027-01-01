#!/bin/sh
# On an emulator: install, start, press through the intro, and be sure it is alive.
set -eu
APP=app.squachbiscuit
adb install -g SquachWatch-Biscuit.apk
adb logcat -c
adb shell am start -W -n $APP/.MainActivity
sleep 25
adb exec-out screencap -p > smoke-1.png
PID=$(adb shell pidof $APP)
size=$(adb shell wm size | tail -1 | sed 's/.*: //')
w=${size%x*}; h=${size#*x}
for i in 1 2 3 4 5 6; do adb shell input tap $((w / 2)) $((h * 6 / 10)); sleep 1; done
adb exec-out screencap -p > smoke-2.png
adb shell input keyevent KEYCODE_HOME
sleep 4
adb shell am start -W -n $APP/.MainActivity
sleep 3
adb exec-out screencap -p > smoke-3.png
adb logcat -d > smoke-log.txt
test "$PID" = "$(adb shell pidof $APP)" || { echo "the app died"; grep -E "AndroidRuntime|DEBUG|FATAL" smoke-log.txt | tail -60; exit 1; }
adb shell dumpsys activity services $APP | grep -q "isForeground=true" || { echo "the service is not running"; exit 1; }
grep -E "FATAL EXCEPTION|ANR in $APP" smoke-log.txt && exit 1
adb logcat -d --pid="$PID" -v brief | tail -25
python3 ci-screens.py
echo "alive, same process, service in the foreground"
