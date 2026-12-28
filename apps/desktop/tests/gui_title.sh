#!/bin/sh
# Uses the title bar of the app on a virtual X server.
# Usage: xvfb-run gui_title.sh <mandua-gui> <screenshot-directory>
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
  echo "gui title test: $1" >&2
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
start() {
  # It starts at the notes, and not at the home.
  grep -qs start_home "$notes/.mandua/settings" || {
    mkdir -p "$notes/.mandua"
    echo 'start_home=off' >>"$notes/.mandua/settings"
  }
  "$app" "$notes" 2>"$notes/errors" &
  pid=$!
  eventually xdotool search --onlyvisible --class mandua-gui
  window=$(xdotool search --onlyvisible --class mandua-gui | head -n 1)
  xdotool windowactivate --sync "$window"
}

# How much the desktop adds around the window, on top.
frame() {
  xprop -id "$window" _NET_FRAME_EXTENTS | sed 's/.*= //' | cut -d, -f3 | tr -d ' '
}

# Where the window is, or how large, as "<a> <b>".
place() {
  xdotool getwindowgeometry --shell "$window" | sed -n 's/^[XY]=//p' | xargs
}
size() {
  xdotool getwindowgeometry --shell "$window" |
    sed -n 's/^\(WIDTH\|HEIGHT\)=//p' | xargs
}

# The other window that is open, as "<x> <y> <width>".
other() {
  for id in $(xdotool search --onlyvisible --class mandua-gui 2>/dev/null); do
    [ "$id" = "$window" ] ||
      xdotool getwindowgeometry --shell "$id" |
      sed -n 's/^\(X\|Y\|WIDTH\)=//p' | xargs
  done | sort -u | tail -n 1
}

# The tests of the rest run with the title bar of the desktop.
unset GTK_CSD
start
resize 1000 600
xdotool windowmove --sync "$window" 100 80
sleep 0.3
shot start
[ "$(frame)" = 0 ] || fail "there are two title bars: $(frame)"

# The logo of the row is the only one: before it there is nothing.
import -window "$window" -crop 10x24+1+8 +repage "$notes/area.png"
[ "$(identify -format %k "$notes/area.png")" -le 6 ] || fail "two logos"

# Pulling at its empty part moves the window.
xdotool mousemove --window "$window" 800 19 mousedown 1
for step in 1 2 3 4 5; do
  xdotool mousemove_relative 20 10
  sleep 0.05
done
xdotool mouseup 1
sleep 0.4
[ "$(place)" = "200 130" ] || fail "it was not moved: $(place)"

# A double click makes the window as large as the screen, and small again.
double() {
  sleep 0.6
  xdotool mousemove --window "$window" 800 19 click --repeat 2 --delay 80 1
  sleep 0.8
}
double
[ "$(size)" = "1280 800" ] || fail "it does not fill the screen: $(size)"
double
[ "$(size)" = "1000 600" ] || fail "it does not go back: $(size)"

# So does the button for it, which then offers the way back.
xdotool mousemove --window "$window" 948 19 click 1
sleep 0.8
[ "$(size)" = "1280 800" ] || fail "the button does not fill the screen: $(size)"
shot full

# The box around the places keeps away from the edge of the window and from the line under
# the title bar, which is 39 pixels below. Each row of a column through the box is compared
# with the bar beside it.
gaps=$(convert "$shots/full.png" -depth 8 -crop 1x39+640+0 +repage txt:- |
  awk -v bar="$(convert "$shots/full.png" -depth 8 -crop 1x1+440+20 +repage txt:- | awk 'END { print $3 }')" '
    /^#/ { next }
    { if ($3 == bar) { run++; if (!box) top++ } else { box = 1; run = 0 } }
    END { print top + 0, run + 0 }')
above=${gaps% *}
below=${gaps#* }
[ "$above" -ge 4 ] && [ "$below" -ge 4 ] && [ $((above - below)) -ge -1 ] &&
  [ $((above - below)) -le 1 ] || fail "the box of the places has gaps of $gaps"
xdotool mousemove --window "$window" 1228 19 click 1
sleep 0.8
[ "$(size)" = "1000 600" ] || fail "the button does not go back: $(size)"

# And the one that puts the window away.
xdotool mousemove --window "$window" 918 19 click 1
sleep 0.5
xprop -id "$window" WM_STATE | grep -q Iconic || fail "it was not put away"
xdotool windowmap --sync "$window" windowactivate --sync "$window"
sleep 0.5

# The menus open under it, and Quick Open in the middle of the window.
xdotool mousemove --window "$window" 80 19 click 1
sleep 0.4
shot menu
set -- $(other)
[ $# = 3 ] || fail "no menu"
[ "$2" -gt 150 ] && [ "$2" -lt 180 ] || fail "the menu is not below: $*"
key Escape Escape
key ctrl+p
shot quick-open
set -- $(other)
[ $# = 3 ] || fail "no Quick Open"
middle=$(($1 + $3 / 2))
[ "$middle" -gt 690 ] && [ "$middle" -lt 710 ] ||
  fail "Quick Open is not in the middle: $*"
key Escape

# Dialogs have the same title bar, and a button to close them.
key ctrl+comma
shot settings
dialog=$(xdotool getactivewindow)
xprop -id "$dialog" _NET_FRAME_EXTENTS | grep -q '[1-9]' &&
  fail "the desktop frames the dialog"
set -- $(xdotool getwindowgeometry --shell "$dialog" | sed -n 's/^WIDTH=//p')
xdotool mousemove --window "$dialog" $(($1 - 22)) 18 click 1
sleep 0.5
[ -z "$(xdotool search --onlyvisible --name '^Settings$')" ] ||
  fail "its button does not close the dialog"

# Its button closes the window, which saves the note.
key ctrl+End
xdotool type --delay 30 " typed"
xdotool mousemove --window "$window" 980 19 click 1
wait "$pid" || fail "application exited with an error"
pid=
grep -q typed "$notes/Note.md" || fail "closing lost what was typed"
! grep -q "BUG\|CRITICAL" "$notes/errors" ||
  fail "GTK complains: $(cat "$notes/errors")"

# A window that filled the screen does again, until it is made smaller.
start
sleep 0.8
[ "$(size)" != "1280 800" ] || fail "it fills the screen by itself"
double
key ctrl+q
wait "$pid" || fail "application exited with an error"
start
sleep 0.8
[ "$(size)" = "1280 800" ] || fail "it forgot that it filled the screen: $(size)"
double
[ "$(size)" != "1280 800" ] || fail "it has no smaller size to go back to"
key ctrl+q
wait "$pid" || fail "application exited with an error"
start
sleep 0.8
[ "$(size)" != "1280 800" ] || fail "it does not remember that it was smaller"
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=

# With the setting, the desktop has its own again.
echo 'system_title_bar=on' >>"$notes/.mandua/settings"
start
sleep 0.5
shot system
[ "$(frame)" -gt 0 ] || fail "the desktop shows no title bar"
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
echo "gui title test passed"
