#!/bin/sh
# Starts the app as the session does, with only its icon, and several at once, under a virtual
# X server and with a stand-in for the icons of a desktop.
# Usage: dbus-run-session -- xvfb-run gui_login.sh <mandua-gui> <screenshot-directory>
set -eu

app=$(readlink -f "$1")
shots=$2
work=$(mktemp -d)
export HOME="$work/home"
unset XDG_CONFIG_HOME XDG_STATE_HOME MANDUA_HOST_NOTES MANDUA_HOST_HOME || true
notes=$HOME/mandua-notes
entry=$HOME/.config/autostart/mandua.desktop
said=$work/said
wm=
desktop=
cleanup() {
  pkill -9 -x mandua-gui || true
  for each in "$wm" "$desktop"; do
    [ -z "$each" ] || kill -9 "$each" 2>/dev/null || true
  done
  rm -rf -- "${work:?}"
}
trap cleanup EXIT

fail() {
  echo "gui login test: $1" >&2
  cat "$said" >&2 || true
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
visible() { xdotool search --onlyvisible --class mandua-gui; }
hidden() { ! visible; }
apps() { pgrep -c -x mandua-gui || true; }
running() { [ "$(apps)" = "$1" ]; }
icon() { sed -n 's/^icon //p' "$said" | tail -n 1; }
icons() { [ "$(grep -c '^icon ' "$said")" = "$1" ]; }
touch_row() {
  gdbus call --session --dest "$(icon)" --object-path /MenuBar \
    --method com.canonical.dbusmenu.Event "$1" clicked '<0>' 0 >/dev/null
}
front() { xdotool windowactivate --sync "$(visible | head -n 1)"; }

mkdir -p "$shots" "$notes/.mandua"
printf '# Milk\n' >"$notes/milk.md"
echo 'start_home=off' >"$notes/.mandua/settings"
mkfifo "$work/touch"
"$(dirname "$app")/mandua-stand-in" 2 <>"$work/touch" >"$said" &
desktop=$!
. "$(dirname "$0")/window_manager.sh"

# Only the icon, which opens the window. With no device, closing it ends the app.
"$app" --hidden &
eventually icons 1
sleep 0.5
visible && fail "it has a window"
touch_row 1
eventually visible
sleep 0.7
import -window root "$shots/from-icon.png"
front
key alt+F4
eventually running 0

# Started again, it shows the same one; hidden, it leaves it as it is.
"$app" --hidden &
eventually icons 2
timeout 15 "$app" --hidden || fail "the second hidden one goes on"
visible && fail "the second hidden one shows the window"
timeout 15 "$app" || fail "it cannot be opened again"
eventually visible
running 1 || fail "there are $(apps)"
pkill -x mandua-gui
eventually running 0

# Several at once are one, with its window if any was started by hand.
for round in 1 2 3 4 5; do
  "$app" --hidden &
  "$app" &
  "$app" --hidden &
  "$app" &
  eventually visible
  eventually running 1
  sleep 0.5
  running 1 || fail "there are $(apps) in round $round"
  pkill -x mandua-gui
  eventually running 0
done

# The switch in the settings.
"$app" &
eventually visible
sleep 0.7
front
key ctrl+comma
eventually xdotool search --onlyvisible --name '^Settings$'
sleep 0.5
key Down Down Down
sleep 0.3
import -window root "$shots/settings.png"
key Tab Tab Tab space
eventually test -f "$entry"
import -window root "$shots/settings-on.png"
grep -qF "\"$app\" \"--hidden\"" "$entry" || fail "it starts $(cat "$entry")"
key Escape
sleep 0.3
front
# With it on, the app stays, also with no device and without asking.
key alt+F4
eventually hidden
sleep 0.5
running 1 || fail "it ended"
timeout 15 "$app" || fail "it cannot be opened with the switch on"
eventually visible
sleep 0.5
front
key ctrl+comma
eventually xdotool search --onlyvisible --name '^Settings$'
sleep 0.5
key Down Down Down Tab Tab Tab space
eventually test ! -e "$entry"
key Escape
sleep 0.3
front
key alt+F4
eventually running 0

# Notes on a disk that is not there yet: the hidden one waits, and asks nothing.
echo "Exec=\"$app\" \"--hidden\"" >"$entry"
mv "$notes" "$work/away"
"$app" --hidden &
sleep 1.5
visible && fail "it asks about the folder"
running 1 || fail "it does not wait"
count=$(grep -c '^icon ' "$said")
mv "$work/away" "$notes"
eventually icons $((count + 1))
visible && fail "it has a window after waiting"
echo "gui login test passed"
