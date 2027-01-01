#!/bin/sh
# Tests on an emulated phone, inside the image of the app: those of the core, those of
# the editor, and journeys through the app with a server and a computer.
# Usage: on_phone.sh alone|reminders|editor|connected <folder of the Android build> \
#          <folder of the build for computers> <screenshots>
# The first is the core, and one phone with nothing else.
set -eu

part=$1
build=$2
host=$3
pictures=$4
here=$(dirname "$0")
work=$(mktemp -d)
there=/data/local/tmp/mandua
app=io.github.apojomovsky.mandua
server_pid=
cleanup() {
  [ -z "$server_pid" ] || kill "$server_pid" 2>/dev/null || true
  adb emu kill >/dev/null 2>&1 || true
  rm -rf -- "${work:?}"
}
trap cleanup EXIT

fail() {
  echo "test on the phone: $1" >&2
  adb exec-out screencap -p >"$pictures/failure.png" 2>/dev/null || true
  [ ! -f "$work/server.log" ] || tail -20 "$work/server.log" >&2
  # Each journey leaves how it ended.
  adb pull $there/pictures/. "$pictures" >/dev/null 2>&1 || true
  adb logcat -d -s AndroidRuntime:E Journey:E DEBUG:F libc:F 2>/dev/null | tail -40 >&2
  # Whether a notification that should be gone is kept by Android or by the app.
  adb shell "su root sh -c 'date; dumpsys notification --noredact | grep $app
    cat /data/data/$app/files/notes/.mandua/reminders'" 2>/dev/null |
    cut -c1-300 | tail -40 >&2 || true
  exit 1
}

# The output has to be read: adb ends well also when tests fail.
instrument() {
  timeout 400 adb shell am instrument -w -r "$@" >"$work/log" 2>&1 || true
  if ! grep -q '^OK (' "$work/log"; then
    grep -vE 'INSTRUMENTATION_STATUS: (id|numtests|current|class|stream=$)' "$work/log" |
      tail -60 >&2
    fail "$*"
  fi
  sed -n 's/^OK (/  passed (/p' "$work/log"
}

wait_for_phone() {
  tries=120
  until [ "$(adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ]; do
    tries=$((tries - 1))
    [ "$tries" -gt 0 ] || { echo "Android did not start again" >&2; exit 1; }
    sleep 1
  done
}

mkdir -p "$pictures"
sh "$here/emulator.sh" "tests-$part" -no-window -no-snapshot -wipe-data -gpu swiftshader_indirect
if [ "$part" = connected ]; then
  # In Spanish, where the journeys that are not about that ask for English. The option of
  # the emulator restarts Android without saying when it is ready, and leaves no network.
  adb shell "su root sh -c 'setprop persist.sys.locale es-PY; setprop sys.boot_completed 0'"
  adb reboot
  wait_for_phone
fi
adb shell "for scale in window_animation_scale transition_animation_scale animator_duration_scale; do
  settings put global \$scale 0; done
  settings put secure show_ime_with_hard_keyboard 0
  settings put global hide_error_dialogs 1
  mkdir -p $there/home $there/pictures; chmod 777 $there"

picture=$work/picture.png
convert -size 300x200 gradient:orange-purple "$picture"

# The app as it is given to people.
install_app() {
  adb install "$build/apk/mandua-emulator.apk" >/dev/null
  adb install "$build/apk/journeys.apk" >/dev/null
}
journey() {
  instrument "$@" app.mandua.journeys/androidx.test.runner.AndroidJUnitRunner
}

test_app_alone() {
  install_app
  echo "Journeys of one phone:"
  # Asking for it has a journey of its own.
  adb shell pm grant $app android.permission.POST_NOTIFICATIONS
  adb push "$picture" "/sdcard/Download/A picture.png" >/dev/null
  adb shell 'content call --uri content://media --method scan_volume --arg external_primary' >/dev/null
  journey -e class app.mandua.journeys.NotesTest
  stored=$(adb shell 'find /sdcard/Download /sdcard/Documents -name "For Ana.pdf"' | head -1 | tr -d '\r')
  adb pull "$stored" "$work/stored.pdf" >/dev/null || fail "the PDF file was not stored"
  pdftotext "$work/stored.pdf" - | grep -q "The plan" || fail "the PDF file lacks the text"
}

test_reminders() {
  install_app
  echo "Reminders:"
  # The alarm would otherwise be minutes late, as Android may choose.
  adb shell appops set $app SCHEDULE_EXACT_ALARM allow
  journey -e class app.mandua.journeys.RemindersTest#a_remindsWithTheAppClosed
  journey -e class app.mandua.journeys.RemindersTest#b_isSetBeforeRestarting
  adb shell setprop sys.boot_completed 0 2>/dev/null || true
  adb reboot
  sleep 5
  adb wait-for-device
  wait_for_phone
  adb shell 'wm dismiss-keyguard' || true
  journey -e class app.mandua.journeys.RemindersTest#c_remindsAfterRestarting
}

test_core() {
  echo "The core:"
  adb push "$build/x86_64/mandua_core_tests" "$build/jniLibs/x86_64/libmerman_ffi.so" \
    "$build/jniLibs/x86_64/libmandua_reach.so" \
    "$build/assets/fonts" $there >/dev/null
  # The relays are on this computer, and go on while their input does.
  relays=
  for port in 18801 18802; do
    sleep 1200 | /opt/reach/bin/relay $port >/dev/null &
    adb reverse tcp:$port tcp:$port >/dev/null
    relays=$relays${relays:+,}http://127.0.0.1:$port
  done
  adb shell "cd $there && LD_LIBRARY_PATH=. TMPDIR=$there/home MANDUA_RELAYS=$relays \
    ./mandua_core_tests" \
    >"$work/core.log" 2>&1 || { tail -60 "$work/core.log" >&2; fail "the core"; }
  tail -2 "$work/core.log"
}

test_editor() {
  echo "The editor:"
  adb install "$build/apk/debug.apk" >/dev/null
  adb install "$build/apk/debug-tests.apk" >/dev/null
  instrument $app.test/androidx.test.runner.AndroidJUnitRunner
  adb uninstall $app.test >/dev/null
  adb uninstall $app >/dev/null
}

export MANDUA_PASSPHRASE="correct horse battery"
serve() {
  "$host/mandua-server" "$work/server" --port 18787 >"$work/server.log" 2>&1 &
  server_pid=$!
  tries=50
  until curl -sk -o /dev/null https://127.0.0.1:18787; do
    tries=$((tries - 1))
    [ "$tries" -gt 0 ] || fail "the server did not start"
    sleep 0.1
  done
}
on_computer() {
  "$host/mandua" "$work/computer" "$@"
}
# After a restart its network may come later than the rest.
phone_has_network() {
  tries=60
  until adb shell ping -c 1 -W 1 10.0.2.2 >/dev/null 2>&1; do
    tries=$((tries - 1))
    [ "$tries" -gt 0 ] || fail "the phone has no network"
    sleep 1
  done
}
# Waits until a journey says so, by leaving a file.
phone_says() {
  tries=300
  until adb shell "[ -f $there/$1 ]"; do
    tries=$((tries - 1))
    [ "$tries" -gt 0 ] || return 1
    sleep 0.1
  done
}
# Without a server, as most people will have it.
test_app_beside() {
  echo "A phone and a computer:"
  phone_has_network
  adb shell pm grant $app android.permission.ACCESS_LOCAL_NETWORK
  mkdir "$work/beside"
  printf 'Hello, phone\n' | "$host/mandua" "$work/beside" put "From the computer"
  mkfifo "$work/typed"
  "$host/mandua_computer" "$work/beside" <"$work/typed" >"$work/link" &
  beside=$!
  exec 3>"$work/typed"
  tries=100
  until [ -s "$work/link" ]; do
    tries=$((tries - 1))
    [ "$tries" -gt 0 ] || fail "the computer gave no code"
    sleep 0.1
  done
  (
    tries=600
    until number=$(adb shell "ls $there" | tr -d '\r' | sed -n 's/^number-//p') && [ -n "$number" ]; do
      tries=$((tries - 1))
      [ "$tries" -gt 0 ] || exit 1
      sleep 0.1
    done
    echo "$number" >&3
    # The app would do it by itself, through the same window.
    until grep -q connected "$work/link"; do sleep 0.1; done
    "$host/mandua" "$work/beside" sync >/dev/null
  ) &
  typing=$!
  journey -e class app.mandua.journeys.ComputerTest -e link "'$(head -n 1 "$work/link")'"
  wait "$typing" || fail "no number was shown"
  exec 3>&-
  wait "$beside" || fail "the computer did not connect the phone"
  # The command serves the notes while it runs.
  "$host/mandua" "$work/beside" sync >/dev/null
  "$host/mandua" "$work/beside" show "From the phone" | grep -q "Hello, computer" ||
    fail "nothing came from the phone beside"
  adb shell pm clear $app >/dev/null
}
test_app_connected() {
  install_app
  echo "In Spanish:"
  journey -e class app.mandua.journeys.SpanishTest
  adb shell pm clear $app >/dev/null
  adb shell cmd locale set-app-locales $app --user 0 --locales en
  test_app_beside
  adb shell cmd locale set-app-locales $app --user 0 --locales en
  echo "Journeys with a server:"
  serve
  MANDUA_CODE=$("$host/mandua-server" "$work/server" code --address 127.0.0.1:18787)
  export MANDUA_CODE
  mkdir "$work/computer"
  printf 'Hello, phone\n\n![A picture](assets/picture.png)\n' |
    on_computer put "From the computer"
  mkdir "$work/computer/assets"
  cp "$picture" "$work/computer/assets/picture.png"
  on_computer sync setup >/dev/null
  phone_has_network
  # What the phone calls this computer.
  code=$("$host/mandua-server" "$work/server" code --address 10.0.2.2:18787)
  journey -e class app.mandua.journeys.SyncTest#a_connects -e code "'$code'"
  on_computer sync >/dev/null
  on_computer show "From the phone" | grep -q "Hello, computer" ||
    fail "nothing came from the phone"

  adb shell pm revoke $app android.permission.ACCESS_LOCAL_NETWORK
  journey -e class app.mandua.journeys.SyncTest#isBlocked

  (
    phone_says listening || exit 1
    printf '# From the phone\n\nHello again\n' | on_computer put "From the phone"
    on_computer sync >/dev/null
  ) &
  computer=$!
  journey -e class app.mandua.journeys.SyncTest#b_hears
  wait "$computer" || fail "the computer could not send its change"
  (
    phone_says reading || exit 1
    on_computer delete "From the phone"
    on_computer sync >/dev/null
  ) &
  computer=$!
  journey -e class app.mandua.journeys.SyncTest#b_restores
  wait "$computer" || fail "the computer could not delete the note"
  on_computer sync >/dev/null
  on_computer show "From the phone" | grep -q "Hello again" ||
    fail "what the phone restored did not come back"
  journey -e class app.mandua.journeys.SyncTest#b_pulls
  journey -e class app.mandua.journeys.SyncTest#b_namesDevices
  journey -e class app.mandua.journeys.SyncTest#b_removesADevice
  if on_computer sync >/dev/null 2>&1; then fail "a removed device synchronizes"; fi
  MANDUA_CODE=$("$host/mandua-server" "$work/server" code --address 127.0.0.1:18787)
  on_computer sync setup >/dev/null

  kill "$server_pid"
  wait "$server_pid" || true
  server_pid=
  journey -e class app.mandua.journeys.SyncTest#c_leavesWithoutNetwork
  # Nobody opens the app from here on.
  serve
  tries=90
  until on_computer sync >/dev/null && on_computer list | grep -q Alone &&
    on_computer show Alone | grep -q "Written alone"; do
    tries=$((tries - 1))
    [ "$tries" -gt 0 ] || fail "nothing was sent from the background"
    sleep 1
  done
  if grep -rq "Written alone" "$work/server"; then fail "plaintext on the server"; fi
}

case $part in
  alone) test_app_alone ;;
  reminders) test_reminders ;;
  editor) test_editor ;;
  connected)
    test_core
    test_editor
    test_app_connected
    ;;
esac
adb pull $there/pictures/. "$pictures" >/dev/null
echo "tests of the phone passed: $part"
