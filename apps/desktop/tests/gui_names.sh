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
printf -- '- [ ] Rent due:%s\n' "$(date +%F)" >"$notes/Tasks.md"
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
key ctrl+f
names "Find"
key Escape
key ctrl+p
names "Find or create a note" "Results"
key Escape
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
