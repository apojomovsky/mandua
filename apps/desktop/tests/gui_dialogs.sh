#!/bin/sh
# Opens the dialogs with the title bar of the app, and checks that nothing in
# them is cut off, at the usual size and larger.
# Usage: xvfb-run gui_dialogs.sh <mandua-gui> <screenshot-directory> <mandua>
#        <mandua-server>
set -eu

app=$1
shots=$2
cli=$3
server=$4
work=$(mktemp -d)
pid=
wm=
served=
cleanup() {
  [ -z "$served" ] || kill "$served" 2>/dev/null || true
  [ -z "$pid" ] || kill -9 "$pid" 2>/dev/null || true
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  rm -rf -- "$work"
}
trap cleanup EXIT

fail() {
  echo "gui dialogs test: $1" >&2
  import -window root "$shots/failure.png" || true
  exit 1
}

eventually() {
  tries=50
  until "$@" >/dev/null 2>&1; do
    tries=$((tries - 1))
    [ "$tries" -gt 0 ] || fail "timed out: $*"
    sleep 0.1
  done
}

key() {
  xdotool key --delay 60 "$@"
  sleep 0.3
}

# The dialog that is open: a window of the app with a height of its own, as
# menus and tooltips are gone by then.
find_dialog() {
  dialog=
  for id in $(xdotool search --onlyvisible --class mandua-gui 2>/dev/null); do
    [ "$id" = "$window" ] && continue
    eval "$(xdotool getwindowgeometry --shell "$id")"
    [ "$HEIGHT" -lt 150 ] || dialog=$id
  done
  [ -n "$dialog" ]
}
no_dialog() { ! find_dialog; }

# Checks that the buttons at the bottom of a dialog are whole: below them
# there is only its margin, and beside that margin there is something.
whole() {
  import -window "$dialog" "$shots/$1.png"
  size=$(identify -format '%w %h' "$shots/$1.png")
  wide=${size% *}
  high=${size#* }
  margin=$((16 * zoom / 100))
  tall=$((40 * zoom / 100))
  # Away from the line around the window.
  colours=$(convert "$shots/$1.png" -crop \
    "$((wide - 40))x$margin+20+$((high - margin - 4))" +repage \
    -format %k info:)
  [ "$colours" -le 2 ] || fail "$1: cut off at the bottom"
  colours=$(convert "$shots/$1.png" -crop \
    "$((wide - 40))x$tall+20+$((high - margin - tall - 4))" +repage \
    -format %k info:)
  [ "$colours" -gt 8 ] || fail "$1: no buttons at the bottom"
}

run() {
  key ctrl+shift+p
  xdotool type --delay 40 "$1"
  sleep 0.3
  key Return
  eventually find_dialog
  # It may still be getting its size.
  sleep 0.8
}

mkdir -p "$shots"
openbox >/dev/null 2>&1 &
wm=$!
sleep 0.5
# The tests of the rest run with the title bar of the desktop.
unset GTK_CSD

# Two other computers share the notes.
export MANDUA_TOKEN=dialogs-token-0123456789
export MANDUA_PASSPHRASE="correct horse"
"$server" "$work/server" --port 18790 --http >"$work/server.log" &
served=$!
for other in one two; do
  mkdir -p "$work/$other"
  echo "From $other" >"$work/$other/$other.md"
  eventually "$cli" "$work/$other" sync setup http://127.0.0.1:18790
  "$cli" "$work/$other" sync >/dev/null
done

for zoom in 100 150; do
  notes=$work/$zoom
  mkdir -p "$notes/.mandua"
  echo "A note" >"$notes/Note.md"
  steps=0
  [ "$zoom" = 100 ] || steps=4
  printf 'start_home=off\nzoom=%s\n' "$steps" >"$notes/.mandua/settings"
  "$app" "$notes" 2>"$work/errors" &
  pid=$!
  eventually xdotool search --onlyvisible --class mandua-gui
  window=$(xdotool search --onlyvisible --class mandua-gui | head -n 1)
  xdotool windowactivate --sync "$window"
  sleep 0.5

  run "always-on"
  whole "connect-$zoom"
  key alt+a
  sleep 0.5
  whole "connect-advanced-$zoom"
  key Escape
  eventually no_dialog
  run "settings"
  whole "settings-$zoom"
  key Escape
  eventually no_dialog

  # The devices that share the notes, all in sight.
  "$cli" "$notes" sync setup http://127.0.0.1:18790 >/dev/null
  "$cli" "$notes" sync >/dev/null
  run "devices"
  sleep 1
  whole "devices-$zoom"
  key Down Down
  whole "devices-last-$zoom"
  key Escape
  eventually no_dialog
  key ctrl+q
  wait "$pid" || fail "application exited with an error"
  pid=
done
echo "gui dialogs test passed"
