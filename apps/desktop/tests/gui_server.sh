#!/bin/sh
# Goes through setting up an always-on device in the installed application, with an ssh that reaches
# nobody. `make always-on-test` really sets one up.
# Usage: xvfb-run gui_server.sh <installed mandua-gui> <screenshot-directory> <programs>
set -eu

app=$(readlink -f "$1")
shots=$2
names=$(readlink -f "$3")/libmandua_names.so
work=$(mktemp -d)
notes=$work/notes
export MANDUA_NAMES="$work/names"
export GTK_MODULES="$names"
export HOME="$work/home" XDG_STATE_HOME="$work/state" XDG_CONFIG_HOME="$work/config"
pid=
wm=
cleanup() {
  [ -z "$pid" ] || kill -9 "$pid" 2>/dev/null || true
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  rm -rf -- "${work:?}"
}
trap cleanup EXIT

fail() {
  echo "gui server test: $1" >&2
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

says() { eventually grep -q "^says	$1" "$MANDUA_NAMES"; }

mkdir -p "$shots" "$notes/.mandua" "$work/bin" "$HOME"
printf '# Garden\n' >"$notes/Garden.md"
echo 'start_home=off' >"$notes/.mandua/settings"
cat >"$work/bin/ssh" <<'END'
#!/bin/sh
case "$*" in
  *"-l wrong"*) echo "Permission denied (password)." >&2; exit 255 ;;
esac
exec sleep 60
END
chmod +x "$work/bin/ssh"
PATH=$work/bin:$PATH
. "$(dirname "$0")/window_manager.sh"
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
sleep 1

key ctrl+shift+p
xdotool type "devices"
key Return
says "Have your notes on all your devices"
key Tab Tab Tab space
says "Choose a passphrase"
shot 1-passphrase
xdotool type "correct horse"
key Return
says "Save your recovery sheet"
# It is not lost by leaving.
key Escape
says "Save your recovery sheet"
key shift+Tab space
says "I Have It"
key Return
says "Which computer is always on"
shot 2-place
key Tab Tab Tab space
# The page is painted, so what it says is not heard.
says "Close"
sleep 0.5
shot 3-guide
key Escape
key shift+Tab shift+Tab shift+Tab
xdotool type "192.0.2.50"
key Tab
xdotool type "wrong"
key Tab
xdotool type "river stone"
key Return
says "192.0.2.50 did not let you in"
shot 4-refused
key shift+Tab ctrl+a
xdotool type "ana"
key Return
says "Setting up 192.0.2.50"
shot 5-working
# It goes on without its window, which comes back to it.
key Return
says "Have your notes on all your devices"
: >"$MANDUA_NAMES"
key Tab Tab Tab space
says "Setting up 192.0.2.50"
key shift+Tab space
says "Cancelled"
shot 6-cancelled
key Escape
key Escape
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
[ -z "$(ls "$XDG_STATE_HOME/mandua/served" 2>/dev/null)" ] || fail "a server was left here"
echo "gui server test passed"
