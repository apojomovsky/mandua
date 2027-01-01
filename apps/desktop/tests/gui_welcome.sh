#!/bin/sh
# The first run of the desktop app, under a virtual X server.
# Usage: xvfb-run gui_welcome.sh <mandua-gui> <screenshot-directory>
set -eu

app=$1
shots=$2
work=$(mktemp -d)
notes=$work/my-notes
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
  echo "gui welcome test: $1" >&2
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

start() {
  "$app" "$@" 2>"$work/errors" &
  pid=$!
  eventually xdotool search --onlyvisible --class mandua-gui
  sleep 1
}

stop() {
  key ctrl+q
  wait "$pid" || fail "application exited with an error"
  pid=
  ! grep -q "BUG\|CRITICAL" "$work/errors" || fail "GTK complains: $(cat "$work/errors")"
}

mkdir -p "$shots" "$HOME"
usual=$HOME/mandua-notes
accent=FB7A5E
. "$(dirname "$0")/window_manager.sh"

# Nothing was chosen, and it begins at the home, where one can write already.
start
shot first
button=$(python3 "$(dirname "$0")/find_colour.py" "$shots/first.png" "$accent") ||
  fail "no button to start"
click 400 325
text "Buy bread"
key Return
eventually grep -q "Buy bread" "$usual/Tasks.md"
shot written
python3 "$(dirname "$0")/find_colour.py" "$shots/written.png" "$accent" >/dev/null &&
  fail "the welcome stays after writing"
stop

# It goes away when told to, and does not come back.
rm -rf -- "${usual:?}" "$HOME/.config/mandua"
start
# shellcheck disable=SC2086
click $button
shot started
python3 "$(dirname "$0")/find_colour.py" "$shots/started.png" "$accent" >/dev/null &&
  fail "the welcome stays"
grep -q 'fresh=on' "$usual/.mandua/settings" || fail "it is not remembered"
stop

# A folder that has notes is used from then on, without moving anything.
rm -rf -- "${usual:?}" "$HOME/.config/mandua"
mkdir -p "$notes"
printf '# Balcony\n' >"$notes/Balcony.md"
printf '# Boiler\n' >"$notes/Boiler.md"
start
# From the button that starts, which has the keyboard, past the one of the phone.
key Tab Tab space
eventually xdotool search --onlyvisible --name '^Choose the folder of your notes$'
sleep 0.5
xdotool type --delay 20 "$notes"
sleep 0.5
key Return
sleep 0.6
shot folder
eventually xdotool search --onlyvisible --name '^Use this folder$'
key Return
sleep 1.5
shot opened
grep -q "^notes=$notes$" "$HOME/.config/mandua/config" || fail "it is not remembered"
[ "$(xdotool search --onlyvisible --class mandua-gui | wc -l)" -ge 1 ] || fail "no window"
key ctrl+n
xdotool type --delay 30 "Third"
key Return
eventually test -f "$notes/Third.md"
stop

# The same, narrow and light.
rm -rf -- "${usual:?}" "$HOME/.config/mandua"
mkdir -p "$usual/.mandua"
printf 'theme=light\nzoom=3\n' >"$usual/.mandua/settings"
start
shot light
xdotool getactivewindow windowsize 660 700
shot narrow
# In a low one, the keyboard still brings what is under into sight.
xdotool getactivewindow windowsize 660 420
sleep 0.4
key Tab
key shift+Tab
shot low
python3 "$(dirname "$0")/find_colour.py" "$shots/low.png" A83720 >/dev/null ||
  fail "the button with the keyboard is out of sight"
stop

# A folder that had notes and is not there is told, and nothing is made.
printf 'theme=dark\n' >"$usual/.mandua/settings"
printf '# Kept\n' >"$usual/Kept.md"
start
stop
mv "$usual" "$work/away"
start
shot missing
[ ! -e "$usual" ] || fail "an empty folder took the place of the notes"
key Return
[ ! -e "$usual" ] || fail "looking again made a folder"
xdotool search --onlyvisible --class mandua-gui >/dev/null || fail "looking again closed the app"
mv "$work/away" "$usual"
key Return
sleep 1.5
shot found
# It goes while somebody writes, and comes back.
key ctrl+p
text Kept
key Return
key ctrl+End
mv "$usual" "$work/away"
text "typed"
sleep 2
shot unplugged
[ ! -e "$usual" ] || fail "writing made an empty folder"
mv "$work/away" "$usual"
eventually grep -q typed "$usual/Kept.md"
stop
# Leaving is fine too, and so is another folder.
mv "$usual" "$work/away"
start
key Escape
wait "$pid" || fail "leaving is an error"
start
key Tab Return
eventually xdotool search --onlyvisible --name '^Choose the folder of your notes$'
sleep 0.5
xdotool type --delay 20 "$notes"
sleep 0.5
key Return
sleep 0.6
shot other-folder
eventually xdotool search --onlyvisible --name '^Use this folder$'
key Return
sleep 1.5
shot other
grep -q "^notes=$notes$" "$HOME/.config/mandua/config" ||
  fail "the other folder is not remembered: $(cat "$HOME/.config/mandua/config")"
stop
echo "gui welcome test passed"
