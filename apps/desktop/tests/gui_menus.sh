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

# The menu of a row opens with the keyboard, below it.
search() { xdotool mousemove 90 78 click 1; sleep 0.3; }
search
key Down
key shift+F10
eventually is_open
shot row
key Escape
eventually is_closed
key Menu
eventually is_open
# The fifth is to duplicate it.
key Down Down Down Down Down Return
copied() { [ "$(find "$notes" -name "*.md" | wc -l)" = 3 ]; }
eventually copied

# The same in the tasks.
printf -- '- [ ] One\n- [ ] Two\n' >"$notes/Tasks.md"
sleep 1
key ctrl+g
key Right Right
sleep 0.5
key End
key shift+F10
eventually is_open
shot task
key Escape
eventually is_closed
key Escape Escape

# From the list, Tab goes to the connection, which answers, and to the text.
search
xdotool type --delay 30 "Note"
key Down Return
sleep 0.5
search
key Down Tab
shot connection
before=$(xdotool search --onlyvisible --class mandua-gui | wc -l)
key Return
more() { [ "$(xdotool search --onlyvisible --class mandua-gui | wc -l)" -gt "$before" ]; }
eventually more
shot answer
key Escape
sleep 0.5
# The tabs, and then the text.
key Tab Tab
xdotool type --delay 30 "typed here"
key ctrl+s
written() { grep -rq "typed here" "$notes" --include="*.md"; }
eventually written

# In what finds notes there are only two stops: the words, and the rows.
key ctrl+p
sleep 0.5
key Tab Tab
xdotool type --delay 30 "Dragged"
sleep 0.5
shot find
key Return
eventually sh -c "xdotool getwindowname $window | grep -q Dragged"

echo "gui menus test passed"
