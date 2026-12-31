#!/bin/sh
# Home, notes and tasks in the desktop app, under a virtual X server.
# Usage: xvfb-run gui_places.sh <mandua-gui> <screenshot-directory>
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
  echo "gui places test: $1" >&2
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

mkdir -p "$shots" "$notes/.mandua" "$notes/Tasks" "$notes/Garden"
today=$(date +%F)
day() { date -d "$today $1 day" +%F; }
printf 'Garden/Balcony\nGarden/Balcony\n' >"$notes/.mandua/session"
printf 'Garden/Balcony\n' >"$notes/.mandua/recent"
printf -- '# Balcony\n\n- [ ] Fix the drip line due:%s\n- [ ] Buy soil due:%s\n- [ ] Mint\n' \
  "$(day -2)" "$(day 2)" >"$notes/Garden/Balcony.md"
printf '# Trip to Lisbon\n' >"$notes/Lisbon.md"
printf '# Boiler\n' >"$notes/Boiler.md"
printf -- '- [ ] Call Ana due:%s at:17:30\n- [ ] Buy a shelf\n' "$today" >"$notes/Tasks.md"
printf -- '# House\n\n- [ ] Pay rent due:%s at:21:00 every:month\n- [ ] Wash the car\n' \
  "$today" >"$notes/Tasks/House.md"
. "$(dirname "$0")/window_manager.sh"
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
sleep 1
has() {
  grep -qxF -- "$2" "$notes/$1.md" || {
    cat "$notes/$1.md" >&2
    fail "no line in $1: $2"
  }
}
shown() { xdotool getactivewindow getwindowname | grep -q "^$1"; }

# It opens on the home, where Enter goes on with the last note.
eventually shown Home
shot home
# The last row finds any other note, and the gear is in the corner.
key End Return
text "Boil"
key Return
eventually shown Boiler
key alt+Home
eventually shown Home
click 1150 750
eventually xdotool search --onlyvisible --name '^Settings$'
key Escape
eventually shown Home
printf 'Garden/Balcony\n' >"$notes/.mandua/recent"
key ctrl+g
key alt+Home
key Home Return
eventually shown Garden/Balcony
shot note
key alt+Home
eventually shown Home
key ctrl+g
eventually shown Today
shot today
key Right
eventually shown Upcoming
shot upcoming
key Right Right
eventually shown House
shot house

# A new list, a task in it without a date, and one moved to it.
key f
text "Work"
key Return
eventually test -f "$notes/Tasks/Work.md"
eventually shown Work
text "Send the invoice"
key Return
has Tasks/Work "- [ ] Send the invoice"
key Down
key ctrl+e
key Return
has Tasks/Work "- [ ] Send the invoice due:$today"
key Left
eventually shown House
key Down m
text "work"
shot moving
key Return
eventually grep -qxF -- "- [ ] Wash the car" "$notes/Tasks/Work.md"
if grep -q Wash "$notes/Tasks/House.md"; then fail "it is in two lists"; fi
key u
has Tasks/House "- [ ] Wash the car"
if grep -q Wash "$notes/Tasks/Work.md"; then fail "it is still there"; fi
# Deleted, and brought back where it was.
cp "$notes/Tasks/House.md" "$work/house"
key Delete
eventually sh -c "! grep -q 'Pay rent' '$notes/Tasks/House.md'"
shot deleted
key u
eventually cmp -s "$work/house" "$notes/Tasks/House.md"

# Another name, and the trash.
key r
key ctrl+a
text "Home"
key Return
eventually test -f "$notes/Tasks/Home.md"
eventually shown Home
shot renamed
key d
shot trash
key alt+m
eventually test ! -f "$notes/Tasks/Home.md"
eventually shown Today

# From a note, a new task goes to the Inbox, without a date.
key Escape
eventually shown Garden/Balcony
key alt+n
text "Water the ferns"
shot adding
key Return
eventually grep -qxF -- "- [ ] Water the ferns" "$notes/Tasks.md"
shown Garden/Balcony || fail "adding a task left the note"
# One that is in a note stays there.
key ctrl+g
key Down
key Up m
shot stays
has Garden/Balcony "- [ ] Fix the drip line due:$(day -2)"

# The places and the lists take the mouse; Ctrl+Enter opens the note of a task.
click 520 38
eventually shown Home
click 130 470
key ctrl+Return
eventually shown Garden/Balcony
click 600 38
eventually shown Garden/Balcony
click 680 38
eventually shown Today
click 60 166
eventually shown Inbox
shot inbox
click 370 201
shot opened
kill -0 "$pid" 2>/dev/null || fail "the app ended"

# A narrow window has one column, and no names in the row at the top.
key alt+Home
xdotool getactivewindow windowsize 660 700
shot narrow
xdotool getactivewindow windowsize 1200 780
sleep 0.5
kill "$pid"
wait "$pid" 2>/dev/null || true
printf 'start_home=off\n' >"$notes/.mandua/settings"
"$app" "$notes" &
pid=$!
eventually shown Garden/Balcony
shot off
light=$notes/.mandua/settings
key ctrl+q
wait "$pid" 2>/dev/null || true
printf 'theme=light\n' >"$light"
"$app" "$notes" &
pid=$!
eventually shown Home
shot light
kill -0 "$pid" 2>/dev/null || fail "the app ended"
echo "gui places test passed"
