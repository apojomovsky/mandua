#!/bin/sh
# Reminders of tasks with the desktop app open, under a virtual X server and with a
# stand-in for the notifications of a desktop.
# Usage: dbus-run-session -- xvfb-run gui_reminders.sh <mandua-gui> <screenshot-directory>
set -eu

app=$(readlink -f "$1")
build=$(dirname "$app")
shots=$2
work=$(mktemp -d)
export HOME="$work/home"
unset XDG_CONFIG_HOME XDG_STATE_HOME MANDUA_HOST_NOTES MANDUA_HOST_HOME || true
notes=$HOME/mandua-notes
said=$work/said
pid=
wm=
desktop=
cleanup() {
  "$build/mandua-remind" off >/dev/null 2>&1 || true
  for each in "$pid" "$(app_pid)"; do
    [ -z "$each" ] || kill -9 "$each" 2>/dev/null || true
  done
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  [ -z "$desktop" ] || kill "$desktop" 2>/dev/null || true
  rm -rf -- "${work:?}"
}
app_pid() { xdotool search --onlyvisible --class mandua-gui getwindowpid 2>/dev/null | head -1; }
trap cleanup EXIT

fail() {
  echo "gui reminders test: $1" >&2
  cat "$said" "$notes/.mandua/reminders" >&2 || true
  import -window root "$shots/failure.png" || true
  exit 1
}

eventually() {
  tries=70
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
at() { date -d "$1" '+due:%Y-%m-%d at:%H:%M'; }
shown() { xdotool getactivewindow getwindowname | grep -q "^$1"; }
touch_it() { echo "$1" >"$work/touch"; }

mkdir -p "$shots" "$notes/.mandua"
printf 'Plan\nPlan\n' >"$notes/.mandua/session"
printf '# Plan\n\nWords\n' >"$notes/Plan.md"
echo "Another one" >"$notes/Other.md"
mkfifo "$work/touch"
"$build/mandua-stand-in" <>"$work/touch" >"$said" &
desktop=$!
openbox >/dev/null 2>&1 &
wm=$!
sleep 0.5
# It starts at the notes, and not at the home.
grep -qs start_home "$notes/.mandua/settings" || {
  mkdir -p "$notes/.mandua"
  echo 'start_home=off' >>"$notes/.mandua/settings"
}
"$app" &
pid=$!
eventually test -s "$notes/.mandua/reminders"
eventually shown Plan

# It is told, and touching it leads to its line.
{ echo "# Garden"; echo; echo "- [ ] Water $(at now)"; echo "- [ ] Sow"; } >"$notes/Garden.md"
eventually grep -q '^show 1 Water' "$said"
touch_it "1 default"
eventually shown Garden
key ctrl+Home
xdotool type --delay 30 "x"
sleep 0.3
# What is being typed is kept when it is done from the notification.
touch_it "1 done"
eventually grep -q '^x# Garden$' "$notes/Garden.md"
eventually grep -q '^- \[x\] Water' "$notes/Garden.md"
eventually grep -q '^close 1$' "$said"
import -window root "$shots/done.png"

# With the other program too, only that one tells.
"$build/mandua-remind" on >/dev/null
sleep 1.5
echo "- [ ] Call $(at now)" >"$notes/Phone.md"
eventually grep -q '^show 2 Call' "$said"
sleep 1.5
if grep -q '^show 3' "$said"; then fail "both tell"; fi
# It asks the app that is open to show it.
touch_it "2 default"
eventually shown Phone
[ "$(xdotool search --onlyvisible --class mandua-gui | wc -l)" = 1 ] || fail "it opened another window"
# Without that program the app goes on.
"$build/mandua-remind" off >/dev/null
sleep 1.5
echo "- [ ] Weed $(at now)" >"$notes/Weeds.md"
eventually grep -q '^show 3 Weed' "$said"

# Closed, the other one tells, and opens it at the task.
key ctrl+q
wait "$pid" || fail "it ended badly"
pid=
"$build/mandua-remind" on >/dev/null
sleep 1.5
echo "- [ ] Prune $(at now)" >"$notes/Trees.md"
eventually grep -q '^show 4 Prune' "$said"
touch_it "4 default"
eventually shown Trees

# Both are in the settings.
key ctrl+comma
sleep 0.8
xdotool mousemove 450 530 click --repeat 30 --delay 30 5
sleep 1
import -window root "$shots/settings.png"
key Escape
key ctrl+q
sleep 1
[ -z "$(app_pid)" ] || fail "it did not close"
grep -q '^reminders=' "$notes/.mandua/settings" || fail "the setting is not stored"
echo "gui reminders test passed"
