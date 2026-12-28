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
openbox >/dev/null 2>&1 &
wm=$!
sleep 0.5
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

# Opens the menu at a place and closes it, and tells the size that it had.
size_at() {
  xdotool mousemove "$1" 38 click 1
  sleep 0.3
  [ -z "${2:-}" ] || import -window root "$shots/$2.png"
  menu
  xdotool key Escape Escape
  sleep 0.2
}

# Each click opens it or closes it, however fast they come.
xdotool mousemove 67 38
for step in 1 2 3; do
  xdotool click 1
  sleep 0.15
  [ -n "$(menu)" ] || fail "click $step did not open the menu"
  xdotool click 1
  sleep 0.15
  [ -z "$(menu)" ] || fail "click $step did not close the menu"
done
xdotool click 1
sleep 0.15
# Pointing at another one changes to it, and a click there closes that one.
file=$(menu)
xdotool mousemove 208 38
sleep 0.3
view=$(menu)
[ -n "$view" ] && [ "$view" != "$file" ] || fail "the menu did not change"
xdotool click 1
sleep 0.15
[ -z "$(menu)" ] || fail "the second menu did not close"

# Going to another window closes it, also where the desktop itself has the keys
# for that, as then no key comes here.
xdotool mousemove 208 38 click 1
sleep 0.3
[ -n "$(menu)" ] || fail "the menu did not open"
import -window root "$shots/view.png"
xmessage -name other "Another window" &
other=$!
eventually xdotool search --onlyvisible --name other
xdotool windowfocus "$(xdotool search --onlyvisible --name other | head -n 1)"
sleep 0.5
[ -z "$(menu)" ] || fail "the menu stayed over another window"
kill "$other"
sleep 0.3
xdotool windowactivate --sync "$window"
sleep 0.3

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

# The first time after the letters change it has room for all of its items.
before=$(size_at 67)
key ctrl+equal ctrl+equal ctrl+equal ctrl+equal
first=$(size_at 67 larger)
[ "$first" != "$before" ] || fail "the menu did not grow: $first"
[ "$first" = "$(size_at 67)" ] || fail "the menu opened with another size: $first"
key ctrl+0
[ "$(size_at 67 smaller)" = "$before" ] || fail "the menu did not shrink"
shot after

echo "gui menus test passed"
