#!/bin/sh
# Closes the window of the app, which goes on, under a virtual X server and with a stand-in
# for the icons of a desktop.
# Usage: dbus-run-session -- xvfb-run gui_tray.sh <mandua-gui> <screenshot-directory>
#        <mandua> <mandua-server>
set -eu

app=$(readlink -f "$1")
shots=$2
cli=$(readlink -f "$3")
server=$(readlink -f "$4")
work=$(mktemp -d)
export HOME="$work/home"
unset XDG_CONFIG_HOME XDG_STATE_HOME MANDUA_HOST_NOTES MANDUA_HOST_HOME || true
notes=$HOME/mandua-notes
other=$work/other
said=$work/said
pid=
wm=
desktop=
served=
cleanup() {
  for each in "$pid" "$wm" "$desktop" "$served"; do
    [ -z "$each" ] || kill -9 "$each" 2>/dev/null || true
  done
  rm -rf -- "${work:?}"
}
trap cleanup EXIT

fail() {
  echo "gui tray test: $1" >&2
  cat "$said" "$notes/.mandua/settings" >&2 || true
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
visible() { xdotool search --onlyvisible --class mandua-gui; }
hidden() { ! visible; }
gone() { ! kill -0 "$pid"; }
asks() { xdotool search --onlyvisible --name '^Closing the window$'; }
start() {
  "$app" &
  pid=$!
  eventually visible
  sleep 0.7
  xdotool windowactivate --sync "$(visible | head -n 1)"
}
close_window() { key alt+F4; }
# What the menu of the last icon has, and touching one of its rows.
icon() { sed -n 's/^icon //p' "$said" | tail -n 1; }
icons() { grep -c '^icon ' "$said" || true; }
menu() {
  gdbus call --session --dest "$(icon)" --object-path /MenuBar \
    --method "com.canonical.dbusmenu.$1" "$2" "$3" "$4" ${5:+"$5"}
}
rows() { menu GetLayout 0 -- -1 '[]' 2>/dev/null || menu GetLayout 0 1 '[]'; }
touch_row() { menu Event "$1" clicked '<0>' 0 >/dev/null; }

mkdir -p "$shots" "$notes/.mandua" "$other"
printf '# Shared\n' >"$notes/shared.md"
echo 'start_home=off' >"$notes/.mandua/settings"
mkfifo "$work/touch"
"$(dirname "$app")/mandua-stand-in" 2 <>"$work/touch" >"$said" &
desktop=$!
. "$(dirname "$0")/window_manager.sh"

# With nobody to stay for, closing the window ends the app.
# The desktop is light, and so is the app, until the desktop is dark.
colour() { import -window root -crop 1x1+600+500 -format '%[fx:int(100*luminance)]' info:; }
looks() { [ "$(colour)" -gt 50 ] && is=light || is=dark; [ "$is" = "$1" ]; }
start
eventually looks light
import -window root "$shots/light.png"
echo "1 scheme" >"$work/touch"
eventually looks dark
echo "2 scheme" >"$work/touch"
eventually looks light
# Whoever chooses one keeps it.
key ctrl+shift+p
xdotool type --delay 30 "light theme"
key Return
eventually looks dark
eventually grep -qx theme=dark "$notes/.mandua/settings"
close_window
eventually gone
[ "$(icons)" = 0 ] || fail "there is an icon with no device"

export MANDUA_TOKEN=smoke-test-token-0123456789
export MANDUA_PASSPHRASE="correct horse battery"
"$server" "$work/server" --port 18796 --http >"$work/server.log" &
served=$!
eventually curl -s -o /dev/null http://127.0.0.1:18796
"$cli" "$notes" sync setup http://127.0.0.1:18796 >/dev/null
"$cli" "$other" sync setup http://127.0.0.1:18796 >/dev/null

# With one, it asks the first time, and goes on with an icon.
start
close_window
eventually asks
import -window root "$shots/asks.png"
key Return
eventually hidden
kill -0 "$pid" || fail "it ended"
eventually grep -q '^icon ' "$said"
rows >"$work/rows" || fail "the icon has no menu"
grep -q "Open Mandu'a" "$work/rows" && grep -q Quit "$work/rows" ||
  fail "the menu is $(cat "$work/rows")"
grep -q "Up to date" "$work/rows" || fail "it does not say how things are: $(cat "$work/rows")"
gdbus call --session --dest "$(icon)" --object-path /StatusNotifierItem \
  --method org.freedesktop.DBus.Properties.Get org.kde.StatusNotifierItem IconPixmap |
  grep -q '(24, 24,' || fail "the icon has no picture"

# What another device writes arrives meanwhile.
printf '# Shared\nfrom elsewhere\n' | "$cli" "$other" put shared
"$cli" "$other" sync >/dev/null
eventually grep -q "from elsewhere" "$notes/shared.md"
visible && fail "the window came back by itself"

# The menu brings it back, with what arrived, and the icon goes away.
touch_row 1
eventually visible
sleep 0.5
import -window root "$shots/back.png"
if rows >/dev/null 2>&1; then fail "the icon stays with the window open"; fi

# It does not ask again. Opening the app again shows the window of the same one.
close_window
eventually hidden
asks && fail "it asks again"
eventually test "$(icons)" = 2
"$app" || fail "it cannot be opened again"
eventually visible
kill -0 "$pid" || fail "it was another one"
[ "$(pgrep -c -x mandua-gui)" = 1 ] || fail "there are two of them"

# Quit is quit, from the menu of the icon and with the keys, and so is the end of the session.
close_window
eventually hidden
eventually test "$(icons)" = 3
touch_row 4
eventually gone
start
key ctrl+q
eventually gone
start
kill "$pid"
eventually gone

# Whoever does not want it says so once.
sed -i '/^told_stays=/d' "$notes/.mandua/settings"
start
close_window
eventually asks
key Escape
eventually gone
grep -qx "stay_open=off" "$notes/.mandua/settings" || fail "it does not remember the answer"
start
close_window
eventually gone
echo "gui tray test passed"
