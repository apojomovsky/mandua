#!/bin/sh
# Tables drawn while writing in the desktop app,
# under a virtual X server.
# Usage: xvfb-run gui_tables.sh <mandua-gui> <screenshot-directory>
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
  echo "gui tables test: $1" >&2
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
printf 'Plan\nPlan\n' >"$notes/.mandua/session"
cat >"$notes/Plan.md" <<'END'
# The trip

| Day | Where | Cost |
| --- | --- | ---: |
| Monday | The **old** harbour and its market, with [[Ana]] and whoever else would like to come along for the day | 120 |
| Tuesday | `beach` | 40 |
| Wednesday | | ~~10~~ |

After it.
END
printf '# Ana\n\n' >"$notes/Ana.md"
. "$(dirname "$0")/window_manager.sh"
# It starts at the notes, and not at the home.
grep -qs start_home "$notes/.mandua/settings" || {
  mkdir -p "$notes/.mandua"
  echo 'start_home=off' >>"$notes/.mandua/settings"
}
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
sleep 1
key ctrl+End
shot drawn

# A click on a cell opens the form there, also in an empty one.
form() { [ "$(xdotool getactivewindow getwindowname)" = "Table" ]; }
closed() { ! form; }
click 756 346
eventually form
shot open
text "rest"
shot typed
# Saving is a single step, which `Ctrl+Z` undoes.
key ctrl+s
eventually closed
key ctrl+s
grep -q '^| Wednesday | rest | ~~10~~ |$' "$notes/Plan.md" || fail "the empty cell did not get the text"
key ctrl+z ctrl+s
grep -q '^| Wednesday | | ~~10~~ |$' "$notes/Plan.md" || fail "the table was not undone in one step"
key ctrl+y ctrl+Home ctrl+End
shot written
click 1086 313
eventually form
text "1"
key Return Return
eventually form
key ctrl+s
eventually closed
key ctrl+s
grep -q '^| Tuesday | `beach` | 401 |$' "$notes/Plan.md" || fail "the click went to another cell"
grep -c '^|' "$notes/Plan.md" | grep -qx 5 || fail "an empty row was written"

# Closing without changes asks nothing, and with them it asks.
click 1086 313
eventually form
key Escape
eventually closed
click 1086 313
eventually form
text "9"
key Escape
shot question
key Left Return
eventually closed
key ctrl+s
grep -q '| 401 |$' "$notes/Plan.md" || fail "what was discarded was saved"

# Nothing else changes.
[ "$(grep -c '' "$notes/Plan.md")" -eq 9 ] || fail "lines were added or lost"

# A link is followed with Ctrl.
key ctrl+End
xdotool mousemove 761 255 keydown ctrl
sleep 0.2
xdotool click 1 keyup ctrl
shown() { xdotool getactivewindow getwindowname | grep -q "^Ana"; }
eventually shown

# A new one, with the keyboard only.
key ctrl+End
text "More:"
key ctrl+t t
eventually form
text "Day"
key Tab
text "Cost"
key Tab
text "Extra"
key ctrl+t x
key ctrl+t a ctrl+t a
key shift+Tab Down
text "Monday"
key Tab
text "3"
key Tab
text "Tuesday"
shot new
key alt+Up
key ctrl+z ctrl+y
key ctrl+s
eventually closed
key ctrl+s
shot created
cat >"$work/wanted" <<'END'

More:

| Day     | Cost |
| ------- | ---: |
| Tuesday |      |
| Monday  |    3 |

END
tail -n +2 "$notes/Ana.md" | diff "$work/wanted" - || fail "the new table is another one"
kill -0 "$pid" 2>/dev/null || fail "the app ended"
echo "gui tables test passed"
