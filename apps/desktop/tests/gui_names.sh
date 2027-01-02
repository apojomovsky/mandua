#!/bin/sh
# Asks what a screen reader finds in the app, on a virtual X server: whatever the keyboard
# can reach has a name.
# Usage: xvfb-run gui_names.sh <mandua-gui> <screenshot-directory>
set -eu

app=$(readlink -f "$1")
shots=$2
notes=$(mktemp -d)
export MANDUA_NAMES="$notes/names"
export GTK_MODULES="$(dirname "$app")/libmandua_names.so"
pid=
wm=
cleanup() {
  [ -z "$pid" ] || kill -9 "$pid" 2>/dev/null || true
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  rm -rf -- "${notes:?}"
}
trap cleanup EXIT

fail() {
  echo "gui names test: $1" >&2
  cat "$MANDUA_NAMES" >&2 || true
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

# Something that is there, by its name, and nothing without one.
names() {
  for name in "$@"; do eventually grep -q "	$name" "$MANDUA_NAMES"; done
  sleep 0.4
  cp "$MANDUA_NAMES" "$shots/$1.txt"
  ! grep '		' "$MANDUA_NAMES" | grep -v 'holds others' >&2 || fail "something has no name beside $1"
}

mkdir -p "$shots" "$notes/.mandua"
printf '# Garden\n\nWater\n' >"$notes/Garden.md"
printf -- '- [ ] Rent due:%s\n- [ ] Water due:%s\n' "$(date +%F)" "$(date +%F)" >"$notes/Tasks.md"
printf '# Shed\n' >"$notes/Shed.md"
printf 'Garden\nGarden\n' >"$notes/.mandua/session"
echo 'start_home=off' >"$notes/.mandua/settings"
. "$(dirname "$0")/window_manager.sh"
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
window=$(xdotool search --onlyvisible --class mandua-gui | head -n 1)
xdotool windowactivate --sync "$window"
resize 1280 760

names "Search notes" "Notes"
# The row where the keyboard is, and what is told when it moves.
row() { eventually grep -q "^row	$1" "$MANDUA_NAMES"; }
told() { eventually grep -q "^$1	$2" "$MANDUA_NAMES"; }
key ctrl+f
names "Find"
key Escape
key ctrl+p
names "Find or create a note" "Results"
xdotool type Shed
told aloud "Shed"
key Escape
# What is searched in the list, each line too.
key ctrl+shift+f
xdotool type Water
sleep 0.3
key Down
row "Garden"
key Down
told told "Water"
key Escape
key alt+Home
row "Continue: Garden"
key Down
told told "Rent, To do, "
key space
told told "Rent, Done, "
key space
key Down
told told "Water, To do, "
key ctrl+g
names "Add a task" "Tasks"
key Down
key ctrl+e
names "Type a date" "Time" "Calendar"
key Escape
key ctrl+comma
names "Theme, System" "Appearance"
for section in Editor Notes Devices Reminders PDF; do
  key Down
  names "$section"
done
names "Paper, A4" "Text size" "Table of contents"
key Escape
key alt+Delete
names "Search the trash" "Trash"
key alt+Delete
names "Search the trash" "Trash"
echo "gui names test passed"
