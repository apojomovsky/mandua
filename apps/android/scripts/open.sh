#!/bin/sh
# Opens the app in an emulated phone with a window, until that is closed.
# Usage: open.sh <apk>
set -eu

here=$(dirname "$0")
echo "Starting the phone..."
# Drawn by the graphics card if it can be used from here.
if ! { [ -w /dev/dri/renderD128 ] && sh "$here/emulator.sh" mine -gpu host 2>/dev/null; }; then
  sh "$here/emulator.sh" mine -gpu swiftshader_indirect
fi
adb install -r "$1" >/dev/null
adb shell am start -n io.github.apojomovsky.mandua/app.mandua.MainActivity >/dev/null
echo "Mandu'a is open. Close the window of the phone to finish; its notes stay."
echo "For the phone, this computer is 10.0.2.2."
while adb get-state >/dev/null 2>&1; do sleep 1; done
