#!/bin/sh
# Goes back and forward through places in notes, in the real application under a virtual X server.
# Usage: xvfb-run gui_history.sh <mandua-gui> <screenshot-directory>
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
  echo "gui history test: $1" >&2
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

# Types an X in a note and takes it away. Usage: typed <note> <line with the X>
typed() {
  text "X"
  key ctrl+s
  eventually grep -qxF -- "$2" "$notes/$1.md"
  key BackSpace ctrl+s
}

text() {
  xdotool type --delay 30 "$1"
  sleep 0.4
}

shot() {
  import -window root "$shots/$1.png"
}

mkdir -p "$shots" "$notes/.mandua"
# A chain of notes, by links in the middle of each.
chain() {
  for i in $(seq 1 80); do
    if [ "$i" = 50 ]; then echo "[[$2]]"; else echo "$1$i"; fi
  done >"$notes/$1.md"
}
chain a b
chain b c
printf 'c1\nc2\nc3\n' >"$notes/c.md"
for i in $(seq 1 80); do printf 'Paragraph %s\n\n' "$i"; done >"$notes/z.md"
. "$(dirname "$0")/window_manager.sh"
# It starts at the notes, and not at the home.
printf 'start_home=off\n' >"$notes/.mandua/settings"
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
sleep 1

to_link() {
  key ctrl+Home
  xdotool key --delay 15 --repeat 49 Down
}
open() {
  key ctrl+p
  text "$1"
  key Return
}

# Two links, and back twice to their lines.
open a
to_link
key F12
to_link
key F12
key Down Down
typed c "Xc3"
key alt+Left
shot 1-back
typed b "[[Xc]]"
key alt+Left
typed a "[[Xb]]"
# Nothing is before, and that is said.
key alt+Left
shot 2-nowhere
typed a "[[Xb]]"
key alt+Right alt+Right
typed c "Xc3"

# A tab that was closed opens again, also with its note renamed.
key ctrl+Tab ctrl+Tab
typed b "[[Xc]]"
key F2
key ctrl+a
text "other"
key Return
eventually test -f "$notes/other.md"
open c
xdotool mousemove 430 84 click 2
sleep 0.8
shot 3-closed
key alt+Left
shot 4-again
typed other "[[Xc]]"

# From the tasks, to the note below them.
key ctrl+g
key alt+Left
typed other "[[Xc]]"

# Formatted, to what was being read.
open z
key alt+p
xdotool mousemove 800 400 click --repeat 10 --delay 60 5
sleep 1
part() {
  import -window root "$shots/$1.png"
  convert "$shots/$1.png" -crop 500x500+400+120 +repage rgb:- | cksum
}
before=$(part 5-read)
open a
key ctrl+Home
[ "$(part 6-other)" != "$before" ] || fail "another note did not open"
key alt+Left
sleep 0.5
[ "$(part 7-read)" = "$before" ] || fail "it is not where it was being read"

key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
echo "gui history test passed"
