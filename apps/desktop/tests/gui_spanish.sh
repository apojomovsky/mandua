#!/bin/sh
# Uses the real application in Spanish under a virtual X server: chosen in the
# settings, commands by their Spanish names, and every window by its title.
# Usage: xvfb-run gui_spanish.sh <mandua-gui> <screenshot-directory>
set -eu

app=$1
shots=$2
notes=$(mktemp -d)
pid=
wm=
cleanup() {
  [ -z "$pid" ] || kill -9 "$pid" 2>/dev/null || true
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  rm -rf -- "$notes"
}
trap cleanup EXIT

fail() {
  echo "gui spanish test: $1" >&2
  import -window root "$shots/failure-spanish.png" || true
  exit 1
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

. "$(dirname "$0")/window.sh"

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

quit() {
  key ctrl+q
  wait "$pid" || fail "application exited with an error"
  pid=
}

command() {
  key ctrl+shift+p
  text "$1"
  key Return
}

# Takes a picture of a dialog and closes it.
dialog() {
  eventually xdotool search --onlyvisible --name "$1"
  sleep 0.4
  shot "$2"
  key Escape
}

mkdir -p "$shots" "$notes/trabajo"
. "$(dirname "$0")/window_manager.sh"

# Chosen in the settings, for the next time.
printf '# Plan\n\n- [ ] uno\n\n```mermaid\nflowchart TD\nA-->B\n```\n' \
  >"$notes/trabajo/Plan.md"
start
key ctrl+comma
eventually xdotool search --onlyvisible --name "^Settings$"
# After the sections, the theme, the accent and the zoom.
key Tab Tab Tab Tab
key Down Down
shot 01-choosing
key Escape
quit
grep -q "^language=es$" "$notes/.mandua/settings" || fail "the language was not stored"

start
shot 02-welcome
key ctrl+comma
eventually xdotool search --onlyvisible --name "^Configuración$"
size() {
  xdotool getwindowgeometry "$(xdotool search --onlyvisible --name "^Configuración$")"
}
first=$(size)
for section in 1-appearance 2-editor 3-notes 4-devices 5-reminders 6-pdf; do
  shot "03-settings-$section"
  [ "$(size)" = "$first" ] || fail "the settings changed their size"
  key Down
done
key Escape
key ctrl+p
shot 04-finder
text "Plan"
key Return
sleep 0.5
key ctrl+End
text "hecho"
shot 05-note
# What Ctrl+T offers has to fit in a small window, in this longer language.
window=$(xdotool search --onlyvisible --class mandua-gui | head -n 1)
resize 1024 700
key ctrl+t
shot 14-formats
key Escape
resize 1280 760
command "mostrar diagramas"
dialog "^Diagrama$" 06-diagram
command "acerca de"
dialog "^Acerca de Mandu'a$" 07-about
command "dispositivos"
dialog "^Dispositivos$" 08-connect
key alt+a
shot 09-menu-file
key Escape Escape
key alt+v
shot 10-menu-view
key Escape Escape
key ctrl+n
shot 11-new
text "trabajo/Lista"
key Return
eventually test -f "$notes/trabajo/Lista.md"
command "mover a la papelera"
shot 12-trash
key alt+m
eventually sh -c "ls '$notes'/.trash/*/files/trabajo/Lista.md"
sleep 0.5
shot 13-trashed
quit
grep -q "^hecho$" "$notes/trabajo/Plan.md" || fail "the note was not saved"
