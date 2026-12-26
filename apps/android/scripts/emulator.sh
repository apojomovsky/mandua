#!/bin/sh
# Starts an emulated phone inside the image of the app and waits until it can be used.
# Usage: emulator.sh <name> [option of the emulator]...
# The phone is kept in ANDROID_AVD_HOME, and made if it is not there.
set -eu

name=$1
shift
phone=${ANDROID_AVD_HOME:?}/$name.avd
# The first that blocks the home network until the user allows it.
system=android-37.0
if [ ! -f "$phone/config.ini" ]; then
  mkdir -p "$phone"
  cat >"$phone/config.ini" <<END
AvdId=$name
PlayStore.enabled=false
abi.type=x86_64
avd.ini.encoding=UTF-8
disk.dataPartition.size=2G
hw.audioInput=no
hw.audioOutput=no
hw.camera.back=none
hw.camera.front=none
hw.cpu.arch=x86_64
hw.cpu.ncore=4
hw.gpu.enabled=yes
hw.keyboard=yes
hw.lcd.density=420
hw.lcd.height=2400
hw.lcd.width=1080
hw.mainKeys=no
hw.ramSize=2048
image.sysdir.1=system-images/$system/default/x86_64/
tag.id=default
END
  printf 'avd.ini.encoding=UTF-8\npath=%s\ntarget=%s\n' "$phone" "$system" \
    >"$ANDROID_AVD_HOME/$name.ini"
fi

# Held for as long as the emulator runs, however that ends. Its own locks are left behind
# when a container is killed, and mean nothing once this one is taken.
exec 9>"$ANDROID_AVD_HOME/$name.running"
if ! flock -n 9; then
  echo "This phone is open already." >&2
  exit 1
fi
rm -f -- "${phone:?}"/*.lock
# A phone made with an earlier system gets the new one, as real ones do.
sed -i "s|^image.sysdir.1.*|image.sysdir.1=system-images/$system/default/x86_64/|" "$phone/config.ini"
sed -i "s|^target=.*|target=$system|" "$ANDROID_AVD_HOME/$name.ini"

log=$ANDROID_AVD_HOME/$name.log
emulator -avd "$name" -no-boot-anim -no-metrics -no-audio "$@" >"$log" 2>&1 &
pid=$!
tries=240
until [ "$(adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ]; do
  tries=$((tries - 1))
  if [ "$tries" = 0 ] || ! kill -0 "$pid" 2>/dev/null; then
    echo "The emulator did not start:" >&2
    tail -20 "$log" >&2
    exit 1
  fi
  sleep 0.5
done
