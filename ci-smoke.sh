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
# The bar's menu: every press is found by its words on the screen.
press() {
  adb shell rm -f /sdcard/ui.xml
  adb shell uiautomator dump /sdcard/ui.xml >/dev/null 2>&1
  at=$(adb exec-out cat /sdcard/ui.xml | python3 -c '
import re, sys
m = re.search(r"text=\"[^\"]*" + re.escape(sys.argv[1]) + r"[^\"]*\"[^>]*bounds=\"\[(\d+),(\d+)\]\[(\d+),(\d+)\]", sys.stdin.read())
if not m: sys.exit("not on screen: " + sys.argv[1])
a, b, c, d = map(int, m.groups()); print((a + c) // 2, (b + d) // 2)' "$1")
  adb shell input tap $at
  sleep 2
}
showing() { adb shell dumpsys activity activities | grep -E "ResumedActivity" | grep -q "$1" || { echo "$1 is not showing"; exit 1; }; }
press "add your Biscuit"
press "Wi-Fi channels"
showing ChannelActivity
press "5 GHz"
press "2.4 GHz"
adb exec-out screencap -p > smoke-channels.png
press "Back"
showing MainActivity
press "add your Biscuit"
press "Show unsupported"
press "add your Biscuit"
press "Hide unsupported"
press "add your Biscuit"
press "Use the new app art"
sleep 3
adb shell cmd package resolve-activity --brief -c android.intent.category.LAUNCHER $APP | grep -q NewIcon || { echo "the icon did not change"; exit 1; }
showing MainActivity
adb logcat -d > smoke-log.txt
test "$PID" = "$(adb shell pidof $APP)" || { echo "the app died"; grep -E "AndroidRuntime|DEBUG|FATAL" smoke-log.txt | tail -60; exit 1; }
adb shell dumpsys activity services $APP | grep -q "isForeground=true" || { echo "the service is not running"; exit 1; }
grep -E "FATAL EXCEPTION|ANR in $APP" smoke-log.txt && exit 1
adb logcat -d --pid="$PID" -v brief | tail -25
python3 ci-screens.py
echo "alive, same process, service in the foreground"
