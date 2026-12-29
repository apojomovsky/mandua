#!/bin/sh
# Takes the pictures of the documentation, of the same notes in each app.
# Usage: pictures.sh desktop|terminal|phone <stage> <notes> <destination> [apk]
set -eu

app=$1
stage=$2
from=$3
out=$4
HOME=$(mktemp -d)
export HOME
notes=$HOME/mandua-notes
server=
cleanup() {
  [ -z "$server" ] || kill "$server" 2>/dev/null || true
  [ "$app" != phone ] || adb emu kill >/dev/null 2>&1 || true
  rm -rf -- "${HOME:?}"
}
trap cleanup EXIT

mkdir -p "$out" "$notes"
cp -R "$from/." "$notes"
note="Projects/Balcony garden"
# Always due around the day of the picture.
day() { date -d "$1 day" +%F; }
mkdir -p "$notes/Tasks"
printf -- '- [ ] Answer the insurance letter due:%s\n- [ ] Call Ana about the keys due:%s at:17:30\n- [ ] Buy a shelf\n' \
  "$(day -1)" "$(day 0)" >"$notes/Tasks.md"
printf -- '# House\n\n- [ ] Pay rent due:%s at:21:00 every:month\n- [ ] Clean the gutters due:%s\n- [ ] Wash the curtains\n' \
  "$(day 0)" "$(day 3)" >"$notes/Tasks/House.md"
printf -- '# Work\n\n- [ ] Send the invoice due:%s\n- [ ] Prepare the meeting due:%s at:10:00\n' \
  "$(day 0)" "$(day 1)" >"$notes/Tasks/Work.md"

# A window that looks like a real one: with its server.
connect() {
  "$stage/mandua-server" "$HOME/server" --port 8787 >/dev/null 2>&1 &
  server=$!
  sleep 1
  MANDUA_CODE=$("$stage/mandua-server" "$HOME/server" code --address 127.0.0.1:8787)
  export MANDUA_CODE MANDUA_PASSPHRASE="only for pictures"
  "$stage/mandua" connect >/dev/null 2>&1
  unset MANDUA_CODE MANDUA_PASSPHRASE
}
settings() {
  mkdir -p "$notes/.mandua"
  printf 'theme=%s\nfresh=on\nstart_home=off\n' "$1" >"$notes/.mandua/settings"
  printf '%s\n%s\n' "$note" "$note" >"$notes/.mandua/session"
}

case $app in
  desktop)
    connect
    openbox >/dev/null 2>&1 &
    export GDK_SCALE=2
    for theme in dark light; do
      settings $theme
      "$stage/mandua-gui" >/dev/null 2>&1 &
      gui=$!
      sleep 4
      window=$(xdotool search --onlyvisible --class mandua-gui | head -n 1)
      xdotool windowsize --sync "$window" 2200 1500 || true
      sleep 1
      # The cursor at the end, where it opens no source.
      xdotool mousemove 1300 1330 click 1 key End mousemove 2540 1590
      sleep 2
      import -window "$window" "$out/desktop-$theme.png"
      xdotool key ctrl+g mousemove 2540 1590
      sleep 2
      import -window "$window" "$out/tasks-$theme.png"
      kill "$gui"
      wait "$gui" || true
    done
    ;;
  terminal)
    connect
    settings dark
    mkdir -p "$HOME/.local/share/fonts"
    cp "$stage"/fonts/*.ttf "$HOME/.local/share/fonts/"
    fc-cache >/dev/null 2>&1
    LC_ALL=C.UTF-8 xterm -u8 -fa "JetBrains Mono" -fs 20 -geometry 104x36 -b 24 -bw 0 +sb -bg '#1f1e24' -fg '#d8d6df' \
      -xrm 'XTerm*directColor: true' -tn xterm-256color -e env COLORTERM=truecolor \
      LANG=C.UTF-8 "$stage/mandua" &
    terminal=$!
    sleep 3
    window=$(xdotool search --onlyvisible --class xterm | tail -n 1)
    # The note formatted, with its diagram.
    xdotool type p
    sleep 2
    import -window "$window" "$out/terminal.png"
    kill "$terminal"
    wait "$terminal" || true
    ;;
  phone)
    id=io.github.apojomovsky.mandua
    here=$(dirname "$0")
    sh "$here/../apps/android/scripts/emulator.sh" pictures -no-window -no-snapshot -wipe-data \
      -gpu swiftshader_indirect
    adb install "$5" >/dev/null
    # Or it asks for it over the picture.
    adb shell pm grant $id android.permission.POST_NOTIFICATIONS
    adb shell am start -W -n $id/app.mandua.MainActivity >/dev/null
    sleep 3
    adb shell am force-stop $id
    adb root >/dev/null
    adb wait-for-device
    folder=/data/data/$id/files/notes
    adb push "$notes/." "$folder" >/dev/null
    adb shell "chown -R \$(stat -c %u:%g /data/data/$id) $folder && restorecon -R $folder"
    adb shell settings put global sysui_demo_allowed 1
    for demo in "enter" "clock -e hhmm 1000" "notifications -e visible false" \
      "battery -e level 100 -e plugged false" "network -e wifi show -e level 4 -e fully true"; do
      # shellcheck disable=SC2086
      adb shell am broadcast -a com.android.systemui.demo -e command $demo >/dev/null
    done
    adb shell cmd uimode night yes >/dev/null
    adb shell am start -W -n $id/app.mandua.MainActivity >/dev/null
    sleep 3
    tap() {
      adb shell uiautomator dump /sdcard/window.xml >/dev/null
      place=$(adb shell cat /sdcard/window.xml | tr '>' '\n' | grep "text=\"$1\"" | head -n 1 |
        sed 's/.*bounds="\[\([0-9]*\),\([0-9]*\)\]\[\([0-9]*\),\([0-9]*\)\]".*/\1 \2 \3 \4/')
      # shellcheck disable=SC2086
      set -- $place
      adb shell input tap $((($1 + $3) / 2)) $((($2 + $4) / 2))
      sleep 2
    }
    adb exec-out screencap -p >"$out/android-home.png"
    tap Notes
    adb shell uiautomator dump /sdcard/window.xml >/dev/null
    adb shell cat /sdcard/window.xml | grep -q 'text="Balcony garden"' || tap Projects
    tap "Balcony garden"
    adb exec-out screencap -p >"$out/android.png"
    ;;
esac
