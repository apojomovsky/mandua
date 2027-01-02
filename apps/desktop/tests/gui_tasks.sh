#!/bin/sh
# Tasks with dates in the desktop app, under a virtual X server.
# Usage: xvfb-run gui_tasks.sh <mandua-gui> <screenshot-directory>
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
  echo "gui tasks test: $1" >&2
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
day() { date -d "$today $1 day" +%F; }
printf 'Plan\nPlan\n' >"$notes/.mandua/session"
cat >"$notes/Plan.md" <<END
# Home

- [ ] Fix the drip line due:$(day -2)
- [ ] Call Ana due:$today at:23:30
- [x] Old one due:$(day -9)
- [ ] Someday
END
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
has() {
  grep -qxF -- "$2" "$notes/$1.md" || {
    cat "$notes/$1.md" >&2
    fail "no line in $1: $2"
  }
}
shown() { xdotool getactivewindow getwindowname | grep -q "^$1"; }

key ctrl+End
shot labels

# The date form: with two keys, by typing, and from its calendar.
key Up
key ctrl+e
shot form
key Return
key ctrl+s
has Plan "- [ ] Someday due:$today"
key ctrl+e
key Down Return
key ctrl+s
has Plan "- [ ] Someday due:$(day 1)"
key ctrl+e
text "in 3 days 9pm"
shot typed
key Return
key ctrl+s
has Plan "- [ ] Someday due:$(day 3) at:21:00"
# The calendar begins on the day that the task has.
key ctrl+e
key Tab Down Right
shot calendar
key Return
key ctrl+s
has Plan "- [ ] Someday due:$(day 11) at:21:00"
key ctrl+e
key Tab Tab
text "8"
key Return
key ctrl+s
# A time alone keeps the day.
has Plan "- [ ] Someday due:$(day 11) at:08:00"
# The hours are one click away. A click on a day chooses it, and the hour may
# follow; the button, or a second click, sets both.
key ctrl+e
# A click before it is there would go to the note behind, and close it.
eventually shown "Set date"
xdotool mousemove 670 239 click 1
sleep 0.5
hours=460
xdotool mousemove 850 $hours click 1
sleep 0.3
shot hour
xdotool mousemove 1 1
key Return
key ctrl+s
eventually grep -q '^- \[ \] Someday due:.* at:21:00$' "$notes/Plan.md"
key ctrl+z
key ctrl+e
key Tab Tab Down
shot next-hour
key Return
key ctrl+s
has Plan "- [ ] Someday due:$(day 11) at:09:00"
key ctrl+z
key ctrl+s
has Plan "- [ ] Someday due:$(day 11) at:08:00"
key ctrl+e
key Escape
# When to remind is after the hour, and goes with it.
key ctrl+e
key Tab Tab Tab Right Right Right space
shot remind
key Return
key ctrl+s
has Plan "- [ ] Someday due:$(day 11) at:08:00 remind:0m,1h"
shot reminds
key ctrl+z
key ctrl+s
has Plan "- [ ] Someday due:$(day 11) at:08:00"
# Any other length: three minutes less than 48, then days with the arrows.
key ctrl+e
key Tab Tab Tab Right Right Right Right Right Right space
text "48"
key Down Down Down
shot adding
key Return
sleep 0.3
shot another
key Right Right Right Right Right Right space
text "3"
key Right Right
key Return Return
key ctrl+s
has Plan "- [ ] Someday due:$(day 11) at:08:00 remind:0m,45m,3d"
key ctrl+z
key ctrl+s
has Plan "- [ ] Someday due:$(day 11) at:08:00"
# So does a click outside, whatever was typed.
key ctrl+e
text "tomorrow"
xdotool mousemove 800 700 click 1
sleep 0.4
key ctrl+s
has Plan "- [ ] Someday due:$(day 11) at:08:00"
key ctrl+e
key Delete
key ctrl+s
has Plan "- [ ] Someday"

# A new line after dating one leaves the date where it was put.
key End
key ctrl+e
key Return
key End Return
text "Next"
key ctrl+s
has Plan "- [ ] Someday due:$today"
has Plan "- [ ] Next"
key ctrl+z ctrl+z ctrl+z
key ctrl+s
has Plan "- [ ] Someday"

# A selection with marks that are not shown can be replaced and removed.
for keys in x Delete ctrl+x; do
  key ctrl+a
  [ "$keys" = x ] && shot selected
  key "$keys"
  key ctrl+s
  if grep -q Someday "$notes/Plan.md"; then fail "not replaced by $keys"; fi
  key ctrl+z
  key ctrl+s
  has Plan "- [ ] Someday"
done
key ctrl+a
key ctrl+v
key ctrl+s
has Plan "- [ ] Someday"
[ "$(grep -c Someday "$notes/Plan.md")" = 1 ] || fail "pasted beside the selection"

# One that repeats moves to its next date, and says which.
key ctrl+End
key Up End Return
text "Rent due:$today every:day"
key Down
shot repeats
click 357 329
shot repeated
key ctrl+s
has Plan "- [ ] Rent due:$(day 1) every:day"
key ctrl+z
key ctrl+s
has Plan "- [ ] Rent due:$today every:day"
key End shift+Home BackSpace BackSpace
key ctrl+s
if grep -q Rent "$notes/Plan.md"; then fail "the line is still there"; fi

# Words become a date on leaving the line, and undoing keeps them.
key End Return
text "Pay rent tomorrow 9pm every month"
shot words
key Return
key ctrl+s
has Plan "- [ ] Pay rent due:$(day 1) at:21:00 every:month"
key ctrl+z
key Down
key ctrl+s
has Plan "- [ ] Pay rent tomorrow 9pm every month"
key ctrl+z ctrl+z ctrl+z
key ctrl+s

# What is due in all notes.
key ctrl+g
eventually shown Today
shot today
key Down space
eventually grep -q '^- \[x\] Call Ana' "$notes/Plan.md"
shot ticked
key ctrl+z
eventually grep -q '^- \[ \] Call Ana' "$notes/Plan.md"
key Up
key ctrl+e
# From its own date, the list begins at today.
key Down Down Return
eventually grep -q "drip line due:$(day 1)" "$notes/Plan.md"
key Up Up
text "Buy milk"
key Return
eventually test -f "$notes/Tasks.md"
has Tasks "- [ ] Buy milk due:$today"
shot added
key Escape Escape
eventually shown Plan
key ctrl+g
eventually shown Today
key Down ctrl+Return
eventually shown Tasks
# The cursor is at the task.
text " and bread"
key ctrl+s
has Tasks "- [ ] Buy milk due:$today and bread"
kill -0 "$pid" 2>/dev/null || fail "the app ended"

# With very large text, the button of the form is still on the screen.
kill "$pid"
wait "$pid" 2>/dev/null || true
printf 'Plan\nPlan\n' >"$notes/.mandua/session"
printf -- '- [ ] Large\n' >"$notes/Plan.md"
echo 'zoom=220' >>"$notes/.mandua/settings"
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
sleep 1
key ctrl+Home
key ctrl+e
shot large
screen=$(xdotool getdisplaygeometry | cut -d" " -f2)
eval "$(xdotool getactivewindow getwindowgeometry --shell)"
bottom=$((Y + HEIGHT))
[ "$X" -ge 0 ] && [ "$Y" -ge 0 ] && [ "$bottom" -le "$screen" ] || fail "the date form ends at $bottom"
# What the keyboard goes to comes into view.
key Tab Tab
shot large-time
click $((X + WIDTH - 60)) $((bottom - 50))
key ctrl+s
has Plan "- [ ] Large due:$(date +%F)"
echo "gui tasks test passed"
