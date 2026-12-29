#!/bin/sh
# Opens and closes the menus on a virtual X server.
# Usage: xvfb-run gui_menus.sh <mandua-gui> <screenshot-directory>
set -eu

app=$1
shots=$2
notes=$(mktemp -d)
pid=
wm=
cleanup() {
  [ -z "$pid" ] || kill -9 "$pid" 2>/dev/null || true
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  rm -rf -- "$notes"
}
trap cleanup EXIT

fail() {
  echo "gui menus test: $1" >&2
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

. "$(dirname "$0")/window.sh"

key() {
  xdotool key --delay 60 "$@"
  sleep 0.3
}

shot() {
  sleep 0.3
  import -window root "$shots/$1.png"
}

mkdir -p "$shots" "$notes/.mandua"
echo "A note" >"$notes/Note.md"
. "$(dirname "$0")/window_manager.sh"
# It starts at the notes, and not at the home.
grep -qs start_home "$notes/.mandua/settings" || {
  mkdir -p "$notes/.mandua"
  echo 'start_home=off' >>"$notes/.mandua/settings"
}
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
window=$(xdotool search --onlyvisible --class mandua-gui | head -n 1)
xdotool windowactivate --sync "$window"
resize 1280 760

# The size of the open menu, or nothing.
menu() {
  for id in $(xdotool search --onlyvisible --class mandua-gui); do
    [ "$id" = "$window" ] ||
      xdotool getwindowgeometry "$id" | sed -n 's/^ *Geometry: //p'
  done | sort -u
}

is_open() {
  [ -n "$(menu)" ]
}

is_closed() {
  [ -z "$(menu)" ]
}

# A click opens it.
xdotool mousemove 67 38
xdotool click 1
eventually is_open
# Pointing at another one changes to it, and a click there closes that one.
file=$(menu)
xdotool mousemove 208 38
is_another() {
  view=$(menu)
  [ -n "$view" ] && [ "$view" != "$file" ]
}
eventually is_another
xdotool click 1
eventually is_closed

# Pressing, dragging and letting go picks a command, as ever.
xdotool mousemove 67 38 mousedown 1
sleep 0.7
xdotool mousemove 100 72
sleep 0.3
xdotool mouseup 1
sleep 0.5
xdotool type --delay 30 "Dragged"
key Return
eventually test -f "$notes/Dragged.md"

echo "gui menus test passed"
