#!/bin/sh
# A task that is opened in its place in the desktop app, under a virtual X server.
# Usage: xvfb-run gui_task_open.sh <mandua-gui> <screenshot-directory>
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
  echo "gui task-open test: $1" >&2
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

mkdir -p "$shots" "$notes/.mandua"
today=$(date +%F)
printf 'Plan\nPlan\n' >"$notes/.mandua/session"
printf '# Plan\n' >"$notes/Plan.md"
cat >"$notes/Tasks.md" <<END
# Tasks

- [ ] Paint the door due:$today at:23:30
  Ask Ana for the colour.
  - [x] Buy paint
  - [ ] Sand it
    twice
- [ ] Call the bank due:$today at:23:40
END
. "$(dirname "$0")/window_manager.sh"
# It starts at the notes, and not at the home.
echo 'start_home=off' >>"$notes/.mandua/settings"
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
sleep 1
shown() { xdotool getactivewindow getwindowname | grep -q "^$1"; }
has() { eventually grep -qxF -- "$1" "$notes/Tasks.md"; }

key ctrl+g
eventually shown Today
shot closed
key Return
shot open
# Each part is written on leaving it, and the date stays.
text " blue"
key Tab
has "- [ ] Paint the door blue due:$today at:23:30"
key ctrl+End
text "!"
key Tab
has "  Ask Ana for the colour.!"
# From the text to the note, and through the steps to one more.
key Tab Tab space
has "  - [x] Sand it"
key Tab Tab
text "Second coat"
key Return
has "  - [ ] Second coat"
text "Clean up"
key Return
has "  - [ ] Clean up"
has "    twice"
shot changed
key ctrl+z
eventually sh -c "! grep -q 'Clean up' '$notes/Tasks.md'"
# Another device changes what is being written.
text "x"
key BackSpace shift+Tab
key ctrl+a
text "Third coat"
sed -i 's/Second coat/Last coat/' "$notes/Tasks.md"
key Tab
shot asks
has "  - [ ] Last coat"
key Return
has "  - [ ] Third coat"
key Escape
shot closed-again
# Its note is one key away, open or not.
key ctrl+Return
eventually shown Tasks
key ctrl+g
eventually shown Today
key Down Return
text " again"
key ctrl+Return
eventually shown Tasks
has "- [ ] Call the bank again due:$today at:23:40"
kill -0 "$pid" 2>/dev/null || fail "the app ended"
echo "gui task-open test passed"
