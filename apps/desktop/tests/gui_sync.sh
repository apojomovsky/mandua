#!/bin/sh
# Drives sync and its setup in the real application under a virtual X server.
# Usage: xvfb-run gui_sync.sh <mandua-gui> <screenshot-directory> <mandua>
#        <mandua-server>
set -eu

app=$1
shots=$2
cli=$3
server=$4
work=$(mktemp -d)
notes=$work/a
pid=
wm=
served=
fresh=
joined=
cleanup() {
  [ -z "$joined" ] || kill "$joined" 2>/dev/null || true
  [ -z "$fresh" ] || kill "$fresh" 2>/dev/null || true
  [ -z "$pid" ] || kill -9 "$pid" 2>/dev/null || true
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  [ -z "$served" ] || kill "$served" 2>/dev/null || true
  rm -rf -- "$work"
}
trap cleanup EXIT

fail() {
  echo "gui sync test: $1" >&2
  import -window root "$shots/failure-sync.png" || true
  exit 1
}

click() {
  xdotool mousemove "$1" "$2"
  sleep 0.1
  xdotool click 1
  sleep 0.6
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

text() {
  xdotool type --delay 30 "$1"
  sleep 0.4
}

shot() {
  import -window root "$shots/$1.png"
}

start() {
  # It starts at the notes, and not at the home.
  grep -qs start_home "$notes/.mandua/settings" || {
    mkdir -p "$notes/.mandua"
    echo 'start_home=off' >>"$notes/.mandua/settings"
  }
  "$app" "$notes" &
  pid=$!
  eventually xdotool search --onlyvisible --class mandua-gui
  sleep 1
}

setting() {
  grep -q "^$1$" "$notes/.mandua/settings"
}

mkdir -p "$shots"
. "$(dirname "$0")/window_manager.sh"

# Automatic sync: edits reach another device, and theirs appear here.
export MANDUA_TOKEN=smoke-test-token-0123456789
export MANDUA_PASSPHRASE="correct horse battery"
"$server" "$work/server" --port 18788 --http >"$work/server.log" &
served=$!
eventually curl -s -o /dev/null http://127.0.0.1:18788
notes=$work/a
other=$work/b
mkdir "$notes" "$other"
printf '# Shared\n' >"$notes/shared.md"
"$cli" "$notes" sync setup http://127.0.0.1:18788 >/dev/null
"$cli" "$other" sync setup http://127.0.0.1:18788 >/dev/null

# Waits until the other device receives a line containing the given text.
received() {
  tries=30
  until "$cli" "$other" sync >/dev/null &&
    "$cli" "$other" show shared | grep -q "$1"; do
    tries=$((tries - 1))
    [ "$tries" -gt 0 ] || fail "not synchronized: $1"
    sleep 0.5
  done
}

start
key ctrl+End
text "from the desktop"
received "from the desktop"

printf '# Shared\nfrom elsewhere\n' | "$cli" "$other" put shared
"$cli" "$other" sync >/dev/null
# Arrives without asking, long before the next look at the server.
eventually grep -q "from elsewhere" "$notes/shared.md"
sleep 1
shot 22-received
key ctrl+shift+p
text "sync now"
key Return
sleep 1
shot 22-synced
# Typing into the reloaded tab must build on what arrived.
key ctrl+End
text "and back"
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
received "and back"
received "from elsewhere"
[ ! -e "$notes/shared-conflict.md" ] || fail "reload caused a conflict"

# What cannot be sent is named with its reason, which a click on the state shows.
truncate -s 33M "$notes/video.mp4"
start
sleep 2
shot 22-needs-a-look
click 100 756
shot 22-left-out
key Escape
rm "$notes/video.mp4"
sleep 3
# Without an answer, it says that the notes are safe.
kill "$served"
key ctrl+End
text " alone"
sleep 7
shot 22-no-server
click 100 756
shot 22-safe
"$server" "$work/server" --port 18788 --http >>"$work/server.log" &
served=$!
eventually curl -s -o /dev/null http://127.0.0.1:18788
# Its button tries again.
key Return
received " alone"
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=

# With an always-on device that does not answer, closing does not keep the window,
# nor stop the app from being opened again, and what was written is sent later.
start
key ctrl+End
text " goodbye"
kill -STOP "$served"
xdotool key ctrl+q
sleep 1
if xdotool search --onlyvisible --class mandua-gui >/dev/null 2>&1; then
  kill -CONT "$served"
  fail "the window stays while the last changes are sent"
fi
kill -0 "$pid" 2>/dev/null || echo "it had nothing to wait for" >&2
first=$pid
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
kill -CONT "$served"
wait "$first" || fail "application exited with an error"
sleep 1
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
received " goodbye"

# A note erased elsewhere while a date is chosen for it: its tab goes after that.
printf -- '- [ ] Rent\n' | "$cli" "$other" put gone
"$cli" "$other" sync >/dev/null
start
eventually test -f "$notes/gone.md"
key ctrl+p
text "gone"
key Return
key ctrl+e
"$cli" "$other" delete gone >/dev/null
"$cli" "$other" sync >/dev/null
eventually test ! -e "$notes/gone.md"
sleep 1
shot 22-gone
key Escape
sleep 1
kill -0 "$pid" || fail "it closed when the note was erased elsewhere"
# It says so until dismissed, and restoring brings it back everywhere.
shot 22-taken
key ctrl+shift+p
text "restore last"
key Return
eventually test -f "$notes/gone.md"
sleep 1
shot 22-back
tries=30
until "$cli" "$other" sync >/dev/null && [ -e "$other/gone.md" ]; do
  tries=$((tries - 1))
  [ "$tries" -gt 0 ] || fail "what was restored did not reach the other device"
  sleep 0.5
done
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=

# Setup in the app: join a vault that there is, after a wrong passphrase.
env -u MANDUA_TOKEN "$server" "$work/joined" --port 18790 >"$work/joined.log" &
joined=$!
eventually curl -sk -o /dev/null https://127.0.0.1:18790
code() { "$server" "$work/joined" code --address 127.0.0.1:18790; }
mkdir "$work/seed"
printf 'from elsewhere\n' >"$work/seed/shared.md"
MANDUA_CODE=$(code) "$cli" "$work/seed" sync setup >/dev/null
"$cli" "$work/seed" sync >/dev/null
notes=$work/c
mkdir "$notes"
start
shot 23-first-launch
key ctrl+shift+p
text "sync now"
key Return
shot 23-start
# After the two large ones.
key Tab Tab space
shot 23-sync-setup
text "mandua://127.0.0.1/#cut-short"
key Return
shot 23-sync-bad-code
key ctrl+a
text "$(code)"
key Return
sleep 1
text "not the passphrase"
key Return
sleep 3
shot 24-sync-refused
[ ! -e "$notes/.mandua/sync.sqlite" ] || fail "wrong passphrase was accepted"
key ctrl+a
text "$MANDUA_PASSPHRASE"
key Return
eventually grep -q "from elsewhere" "$notes/shared.md"
sleep 1
shot 24-sync-joined
# Only at home, then the end, and the devices.
key Tab
key space
sleep 1
key Return
sleep 1
key Escape
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=

# Setup in the app: create the vault of a new server.
env -u MANDUA_TOKEN "$server" "$work/fresh" --port 18789 >"$work/fresh.log" &
fresh=$!
eventually curl -sk -o /dev/null https://127.0.0.1:18789
notes=$work/d
mkdir "$notes"
printf '# First\n' >"$notes/first.md"
start
key ctrl+shift+p
text "devices"
key Return
key Tab Tab Tab space
MANDUA_CODE=$("$server" "$work/fresh" code --address 127.0.0.1:18789)
export MANDUA_CODE
text "$MANDUA_CODE"
key Return
sleep 1
text "$MANDUA_PASSPHRASE"
key Return
sleep 3
shot 25-recovery-key
# It is not lost by leaving.
key Escape
mkdir -p "$work/paper"
key space
sleep 1
key ctrl+a
text "$work/paper/sheet.pdf"
key Return
sleep 2
shot 25-recovery-sheet
[ "$(stat -c %a "$work/paper/sheet.pdf")" = 600 ] || fail "no private recovery sheet"
pdftotext -layout "$work/paper/sheet.pdf" - | grep -Eq '([0-9a-f]{8}-){7}[0-9a-f]{8}' ||
  fail "the key is not whole on a line of the sheet"
pdftoppm -r 60 -png "$work/paper/sheet.pdf" "$shots/25-sheet"
# Saving it is enough to go on.
key Escape
sleep 1
sleep 1
# What to do away from home. Nobody answers by pressing Enter once more.
shot 26-away
key Return
sleep 2
shot 26-away-page
key Escape
key Tab
key space
sleep 1
shot 26-after-setup
key Return
sleep 1
shot 26-devices
# With the keyboard on the list.
key c
sleep 1
text "$MANDUA_PASSPHRASE"
key Return
sleep 3
shot 26-computer
# It is not in the same network, so it gets the long code.
key shift+Tab space
sleep 1
shot 26-device-hidden
key Return
given=$(timeout 5 xclip -selection clipboard -o)
case $given in
  "$MANDUA_CODE") fail "the code of the server was given to another device" ;;
  mandua://*) MANDUA_CODE=$given ;;
  *) fail "the code for another device was not copied" ;;
esac
key shift+Tab space
shot 26-device-shown
key Escape
sleep 1
key Escape
sleep 1
key Escape
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
mkdir "$work/e"
"$cli" "$work/e" sync setup >/dev/null
"$cli" "$work/e" show first | grep -q "^# First$" ||
  fail "created vault did not receive the notes"

# Both devices are listed, and one is given another name.
start
key ctrl+shift+p
text "devices"
key Return
sleep 1
shot 27-devices
text w
sleep 1
shot 27-away-change
key Escape
key Return
shot 27-device-name
key ctrl+a
text "Kitchen"
key Return
sleep 1
shot 27-device-named
# The other one is removed, after a question that can be answered no.
key Down
key Delete
shot 27-device-remove
key Escape
"$cli" "$work/e" sync >/dev/null || fail "removed without a yes"
key Delete
key alt+r
sleep 1
shot 27-device-removed
if "$cli" "$work/e" sync >/dev/null 2>"$work/removed.log"; then
  fail "a removed device synchronizes"
fi
grep -q "was removed" "$work/removed.log" || fail "it was not told why"
# This one disconnects itself, and keeps its notes.
key Up
key Delete
shot 28-disconnect
key Escape
"$cli" "$notes" sync >/dev/null || fail "disconnected without a yes"
key Delete
key alt+d
sleep 2
shot 28-disconnected
if "$cli" "$notes" sync >/dev/null 2>&1; then fail "it is still connected"; fi
"$cli" "$notes" show first | grep -q "^# First$" || fail "it lost its notes"
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=


echo "gui sync test passed"
