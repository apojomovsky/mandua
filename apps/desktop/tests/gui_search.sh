#!/bin/sh
# Searches the list of notes in the real application under a virtual X server.
# Usage: xvfb-run gui_search.sh <mandua-gui> <screenshot-directory>
set -eu

app=$1
shots=$2
work=$(mktemp -d)
notes=$work/notes
pid=
wm=
cleanup() {
  [ -z "$pid" ] || kill -9 "$pid" 2>/dev/null || true
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  rm -rf -- "$work"
}
trap cleanup EXIT

fail() {
  echo "gui search test: $1" >&2
  import -window root "$shots/failure.png" || true
  exit 1
}

# Waits up to five seconds for a command to succeed.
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
  sleep 0.4
}

text() {
  xdotool type --delay 30 "$1"
  sleep 0.4
}

shot() {
  import -window root "$shots/$1.png"
}

mkdir -p "$shots" "$notes/Archive" "$notes/Zoo/trips" "$notes/.mandua"
for i in $(seq 10 60); do printf 'nothing here\n' >"$notes/Zoo/Day $i.md"; done
for i in $(seq 10 39); do printf '# Recipe\n\n- quince, sugar\n' >"$notes/Archive/Recipe $i.md"; done
{
  seq -f 'Day %g' 1 200
  printf 'On the old map, a road to the Camión.\n'
  seq -f 'Road %g' 1 5
} >"$notes/Zoo/trips/Salta.md"
. "$(dirname "$0")/window_manager.sh"
# It starts at the notes, and not at the home, with a folder that is folded.
printf 'start_home=off\n' >"$notes/.mandua/settings"
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
sleep 1
sidebar() {
  import -window root "$shots/$1.png"
  convert "$shots/$1.png" -crop 220x600+0+110 +repage rgb:- | cksum
}

# The folders are scrolled, and one is folded.
xdotool mousemove 120 116 click 1
sleep 0.4
shot 0-folded
xdotool mousemove 120 300 click --repeat 15 --delay 60 5
xdotool mousemove 900 500
sleep 1
before=$(sidebar 1-folders)

# What is found begins at the top. Words at the end of a long note open there.
key ctrl+shift+f
text "old camion"
shot 2-found
key Return
text "X"
key ctrl+s
eventually grep -q '^On the Xold map, a road to the Camión.$' "$notes/Zoo/trips/Salta.md"

# The arrows go through the lines, each shown in its place.
key ctrl+shift+f
text "road"
key Down Down Down
sleep 0.5
shot 3-lines
key Return
text "Y"
key ctrl+s
eventually grep -q '^YRoad 1$' "$notes/Zoo/trips/Salta.md"

key ctrl+shift+f
text "quince"
shot 4-many
# A click on a line, ready to type.
xdotool mousemove 120 195 click 1
sleep 0.6
text "Z"
key ctrl+s
eventually grep -rq '^- Zquince, sugar$' "$notes/Archive"
shot 5-clicked
key ctrl+shift+f
text "zzz"
shot 6-none
# Nothing is there to go to.
key Down Delete Return Escape
sleep 0.5
xdotool mousemove 900 500
sleep 0.5
[ "$(sidebar 7-folders)" = "$before" ] || fail "the folders are not as they were"

# Quick Open leads to those that it does not show.
key ctrl+p
text "sugar"
key Up Up
shot 8-more
key Return
sleep 0.5
shot 9-all
key Escape

key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
echo "gui search test passed"
