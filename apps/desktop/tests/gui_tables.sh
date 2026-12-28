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
printf '# Ana\n' >"$notes/Ana.md"
openbox >/dev/null 2>&1 &
wm=$!
sleep 0.5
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

# A click on a cell is to write in it, also in an empty one.
click 756 346
shot open
text "rest"
shot typed
key ctrl+s
grep -q '^| Wednesday | *rest *| ~~10~~ |$' "$notes/Plan.md" || fail "the empty cell did not get the text"
key ctrl+End
shot written
click 1086 313
text "1"
key ctrl+s
grep -q '^| Tuesday | `beach` | 140 |$' "$notes/Plan.md" || fail "the click went to another cell"

# Nothing else changes.
[ "$(grep -c '' "$notes/Plan.md")" -eq 9 ] || fail "lines were added or lost"

# A link is followed with Ctrl.
key ctrl+End
xdotool mousemove 761 255 keydown ctrl
sleep 0.2
xdotool click 1 keyup ctrl
shown() { xdotool getactivewindow getwindowname | grep -q "^Ana"; }
eventually shown
kill -0 "$pid" 2>/dev/null || fail "the app ended"
echo "gui tables test passed"
