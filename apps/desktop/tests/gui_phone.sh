#!/bin/sh
# Connects a phone and computers to the real application, on a virtual X server.
# Usage: xvfb-run gui_phone.sh <mandua-gui> <screenshot-directory>
set -eu

app=$(readlink -f "$1")
shots=$2
phone=$(dirname "$app")/mandua_phone
work=$(mktemp -d)
notes=$work/notes
export MANDUA_NAMES="$work/names"
export GTK_MODULES="$(dirname "$app")/libmandua_names.so"
export HOME="$work/home" XDG_STATE_HOME="$work/state" XDG_CONFIG_HOME="$work/config"
pid=
wm=
visit=
cleanup() {
  [ -z "$visit" ] || kill "$visit" 2>/dev/null || true
  [ -z "$pid" ] || kill -9 "$pid" 2>/dev/null || true
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  rm -rf -- "${work:?}"
}
trap cleanup EXIT

fail() {
  echo "gui phone test: $1" >&2
  cat "$MANDUA_NAMES" >&2 || true
  import -window root "$shots/failure.png" || true
  exit 1
}

eventually() {
  tries=100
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

shot() {
  sleep 0.4
  import -window root "$shots/$1.png"
}

code() { grep -oE '([0-9A-Z]{5}[ -]){8}[0-9A-Z]{5}' "$MANDUA_NAMES" | head -n 1; }

says() { eventually grep -q "^says	$1" "$MANDUA_NAMES"; }

mkdir -p "$shots" "$notes/.mandua" "$work/phone" "$work/computer" "$work/giver" "$work/home2" "$HOME"
printf '# Garden\n' >"$notes/Garden.md"
echo 'start_home=off' >"$notes/.mandua/settings"
. "$(dirname "$0")/window_manager.sh"
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
sleep 1

key ctrl+shift+p
xdotool type "devices"
key Return
says "Have your notes on all your devices"
shot 0-start
key space
says "Choose a passphrase"
shot 1-passphrase
xdotool type "correct horse"
key Return
says "Save your recovery sheet"
# It is not lost by leaving.
key Escape
says "Save your recovery sheet"
shot 2-recovery-sheet
key shift+Tab space
says "I Have It"
shot 2-recovery-key
key Return
says "Point the camera"
shot 3-scan
key shift+Tab space
says "Type this code on the phone"
shot 4-type
code=$(code)
[ -n "$code" ] || fail "no code to type"
"$phone" "$code" "$work/phone" >"$work/number" &
visit=$!
says "Type the number"
number=$(cat "$work/number")
# Mistakes are told.
xdotool type "$([ "$number" = 0000 ] && echo 0001 || echo 0000)"
sleep 1
shot 5-wrong-number
xdotool type "$number"
wait "$visit" || fail "the phone was not let in"
visit=
says "Your phone is connected"
shot 6-connected
key Return
says "Also when you are away"
shot 6-away
key Escape
sleep 2
# It goes on serving, and leads to the devices, which are two.
says "These devices share your notes"
shot 7-devices

# A computer, which types the code.
: >"$MANDUA_NAMES"
key c
says "Enter your passphrase"
xdotool type "correct horse"
key Return
says "Type this code on the other computer"
shot 8-computer
code=$(code)
"$phone" "$code" "$work/computer" >"$work/number" &
visit=$!
says "Type the number that the other"
shot 9-computer-number
xdotool type "$(cat "$work/number")"
wait "$visit" || fail "the computer was not let in"
visit=
says "Your computers are connected"
shot 10-computer-connected
: >"$MANDUA_NAMES"
key Return
# It was not answered before.
says "Also when you are away"
key Escape
says "These devices share your notes"
key Escape
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=

# And this one as the other computer, with notes of its own.
mkfifo "$work/typed"
env HOME="$work/home2" XDG_STATE_HOME="$work/state2" XDG_CONFIG_HOME="$work/config2" \
  "$(dirname "$app")/mandua_computer" "$work/giver" <"$work/typed" >"$work/link" &
visit=$!
exec 3>"$work/typed"
eventually test -s "$work/link"
mkdir -p "$work/new/.mandua"
printf '# Ideas\n' >"$work/new/Ideas.md"
echo 'start_home=off' >"$work/new/.mandua/settings"
: >"$MANDUA_NAMES"
XDG_STATE_HOME="$work/state3" "$app" "$work/new" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
sleep 1
key ctrl+shift+p
xdotool type "devices"
key Return
says "Have your notes on all your devices"
key Tab Tab space
says "Type the code"
shot 11-type-the-code
xdotool type "$(sed 's/^mandua:[/]*//' "$work/link")"
says "Send the notes of this computer"
shot 12-send
key Tab space
says "Type this number on the other"
shot 13-number
grep -oE '^says	[0-9]{4} *$' "$MANDUA_NAMES" | tail -n 1 | cut -f 2 | tr -d ' ' >&3
says "You are connected"
shot 14-joined
key Return
says "Also when you are away"
key Escape
eventually test -f "$work/new/Ideas.md"
says "These devices share your notes"
key Escape
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
echo "gui phone test passed"
