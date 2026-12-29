#!/bin/sh
# Clicks on the buttons around the notes on a virtual X server.
# Usage: xvfb-run gui_buttons.sh <mandua-gui> <screenshot-directory>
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
  echo "gui buttons test: $1" >&2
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
printf '# Title\n\nSee [[Other]]\n' >"$notes/Note.md"
echo "Other" >"$notes/Other.md"
printf 'Note\nNote\n' >"$notes/.mandua/session"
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


click() {
  xdotool mousemove "$1" "$2" click 1
  sleep 0.5
}

setting() {
  grep -qx "$1" "$notes/.mandua/settings"
}

# The most common colour of an area, which tells what is there.
colour() {
  import -window root -crop "$1" +repage "$notes/area.png"
  convert "$notes/area.png" -format %c -depth 8 histogram:info: |
    sort -rn | head -n 1 | grep -o '#[0-9A-F]*'
}

# Fails unless the area has that colour.
is() {
  # What is under the pointer has another colour.
  xdotool mousemove 700 500
  sleep 0.3
  [ "$(colour "$1")" = "$2" ] || fail "$3: $(colour "$1"), not $2"
}
desk='#171516'
sheet='#1F1C1D'
raised='#2A2627'

shot start
[ "$(xdotool getactivewindow getwindowname)" = "Note — Mandu'a" ] ||
  fail "the note is not open"
# The top row: the sidebar and the backlinks. What is open looks pressed.
is 20x3+1217+27 "$raised" "the button of the open sidebar"
is 20x3+1247+27 "$desk" "the button of the closed backlinks"
click 1227 38
shot no-sidebar
is 100x200+100+400 "$sheet" "the sidebar stays"
is 4x400+3+200 "$desk" "no gap before the sheet"
is 20x3+1217+27 "$desk" "the button looks pressed without the sidebar"
click 1227 38
is 100x200+100+400 "$desk" "the sidebar does not come back"
click 1257 38
shot backlinks
setting backlinks=on || fail "the backlinks are not shown"
is 200x200+1050+400 "$desk" "nothing where the backlinks go"
click 1257 38
setting backlinks=off || fail "the backlinks are not hidden"

# The end of the tabs: the formatted text, alone or beside the note. They leave
# the keyboard in the note.
click 1219 81
shot reading
is 24x3+1207+68 "$raised" "the button of the formatted text"
click 1219 81
key ctrl+End
xdotool type --delay 30 "typed"
key ctrl+s
grep -q '^typed' "$notes/Note.md" || fail "the keyboard is not in the note"
click 1251 81
shot beside
is 24x3+1239+68 "$raised" "the button of the view beside"
click 1251 81
is 24x3+1239+68 "$sheet" "the view beside stays"
# A finger or a pen touches a button without moving over it before, which is what
# a click right after coming from elsewhere looks like.
for time in 1 2 3; do
  click 1251 81
  is 24x3+1239+68 "$raised" "click $time does not show the view beside"
  click 1251 81
  is 24x3+1239+68 "$sheet" "click $time does not hide the view beside"
done

# The sidebar: a new folder, a new note, and the settings at its foot.
click 219 74
xdotool type --delay 30 "work"
key Return
eventually test -d "$notes/work"
click 249 74
xdotool type --delay 30 "Third"
key Return
eventually test -f "$notes/Third.md"
click 249 761
eventually xdotool search --onlyvisible --name '^Settings$'
shot settings
key Escape
sleep 0.3
click 60 761
eventually xdotool search --onlyvisible --name '^Connect an Always-On Device$'
key Escape

key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
echo "gui buttons test passed"
