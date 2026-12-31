#!/bin/sh
# The trash in the desktop app, under a virtual X server.
# Usage: xvfb-run gui_trash.sh <mandua-gui> <screenshot-directory>
set -eu

app=$1
shots=$2
work=$(mktemp -d)
notes=$work/notes
export HOME="$work/home"
unset XDG_CONFIG_HOME XDG_STATE_HOME || true
pid=
wm=
cleanup() {
  [ -z "$pid" ] || kill -9 "$pid" 2>/dev/null || true
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  rm -rf -- "${work:?}"
}
trap cleanup EXIT

fail() {
  echo "gui trash test: $1" >&2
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

text() {
  xdotool type --delay 30 -- "$1"
  sleep 0.3
}

click() {
  xdotool mousemove "$1" "$2"
  sleep 0.1
  xdotool click 1
  sleep 0.4
}

shot() {
  sleep 0.6
  import -window root "$shots/$1.png"
}

mkdir -p "$shots" "$notes/work/old" "$notes/assets"
printf '# Boiler\n\nCall about the **pilot light**, see [[Plan]].\n\n- [ ] Buy a filter\n' >"$notes/Boiler.md"
printf '# Plan\n\nMore.\n' >"$notes/work/Plan.md"
printf '# Ideas\n' >"$notes/work/old/Ideas.md"
printf '# Stays\n' >"$notes/Stays.md"
convert -size 200x120 xc:orange "$notes/assets/rail.png"

trashed() { ls "$notes"/.trash/*/files/$1; }
nothing() { [ -z "$(ls "$notes/.trash" 2>/dev/null)" ]; }
start() {
  "$app" "$notes" >"$work/log" 2>&1 &
  pid=$!
  eventually xdotool search --onlyvisible --class mandua-gui
  sleep 1
}
open_note() {
  key ctrl+p
  text "$1"
  key Return
}

. "$(dirname "$0")/window_manager.sh"
start

# A note goes without a question, and the message brings it back.
open_note Boiler
key ctrl+shift+d
eventually trashed Boiler.md
shot moved
click 479 749
eventually test -f "$notes/Boiler.md"
eventually nothing
shot undone

# What was deleted is there to be read, the latest first.
key ctrl+shift+d
eventually trashed Boiler.md
open_note Plan
key ctrl+shift+d
eventually trashed work/Plan.md
key alt+Delete
shot trash
key Down
shot second
# It cannot be changed there.
key Return
text "x"
grep -q "pilot light" "$notes"/.trash/*/files/Boiler.md || fail "the trash was changed"
key Escape
key u
eventually test -f "$notes/Boiler.md"
[ ! -e "$notes/work/Plan.md" ] || fail "restored another one"
shot restored

# Erasing asks, and does nothing without a yes.
key Delete
shot erase
key Return
trashed work/Plan.md >/dev/null || fail "erased with Cancel"
key Delete
key alt+e
eventually nothing
shot empty
[ -f "$notes/Stays.md" ] || fail "erased a note that was not in the trash"

# Back to the notes, and several at once.
key Escape
for note in Boiler Stays Ideas; do
  open_note "$note"
  key ctrl+shift+d
  eventually sh -c "find '$notes/.trash' -name '$note.md' | grep -q ."
done
key alt+Delete
key space Down space
shot picked
key u
eventually test -f "$notes/Stays.md"
eventually test -f "$notes/work/old/Ideas.md"
[ ! -e "$notes/Boiler.md" ] || fail "restored what was not marked"

# Finding by name, and emptying.
key slash
text "zzz"
shot nothing-found
key Escape
key e
shot asks-to-empty
key alt+e
eventually nothing

# How long things stay is chosen in the settings, and what is older is told.
key Escape
open_note Stays
key ctrl+shift+d
key ctrl+comma
eventually xdotool search --onlyvisible --name "^Settings$"
# The last ones: contents, numbers, size, margin, paper, two reminders, and it.
key shift+Tab
i=0
while [ $i -lt 8 ]; do
  key shift+Tab
  i=$((i + 1))
done
shot period-before
key Down
eventually grep -qx "$(printf 'days\t7')" "$notes/.mandua/trash"
eventually grep -q "^erase" "$notes/.mandua/trash"
shot period
key End
eventually grep -qx "$(printf 'days\t30')" "$notes/.mandua/trash"
shot period-other
key Home
eventually sh -c "[ ! -e '$notes/.mandua/trash' ]"
key Escape
trashed Stays.md >/dev/null || fail "the period erased something at once"

# What cannot be saved is, once it can, without typing.
printf '# Later\n' >"$notes/Later.md"
sleep 1
open_note Later
key ctrl+End
chmod 500 "$notes"
text "typed"
sleep 1
grep -q typed "$notes/Later.md" && fail "a folder that cannot be written to was"
shot not-saved
chmod 700 "$notes"
sleep 1
eventually grep -q typed "$notes/Later.md"

# Two versions of a note stay marked until one is kept.
printf '# Trip\n\nBy bus.\n' >"$notes/Trip.md"
printf '# Trip\n\nBy train.\n' >"$notes/Trip-conflict.md"
sleep 1
open_note Trip-conflict
key Escape
shot versions
key ctrl+shift+p
text "Keep This Version"
key Return
shot versions-asks
key Escape
[ -f "$notes/Trip-conflict.md" ] || fail "kept a version after Cancel"
key ctrl+shift+p
text "Keep This Version"
key Return
key alt+k
eventually sh -c "[ ! -e '$notes/Trip-conflict.md' ]"
eventually grep -q "By train" "$notes/Trip.md"
grep -q "By bus" "$notes"/.trash/*/files/Trip.md ||
  fail "the other version is not in the trash"
shot versions-kept

key ctrl+q
eventually sh -c "! kill -0 $pid"
pid=
echo "gui trash test passed"
