#!/bin/sh
# Looks at tabs and panes while they move, on a virtual X server.
# Usage: xvfb-run gui_motion.sh <mandua-gui> <screenshot-directory>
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
  echo "gui motion test: $1" >&2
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

. "$(dirname "$0")/window.sh"

key() {
  xdotool key --delay 60 "$@"
  sleep 0.3
}

shot() {
  sleep 0.3
  import -window root "$shots/$1.png"
}

mkdir -p "$shots" "$notes/.mandua"
printf '# Title\n\nSee [[Other]]\n' >"$notes/Note.md"
echo "Other" >"$notes/Other.md"
echo "Third" >"$notes/Third.md"
printf 'Note\nOther\nThird\nThird\n' >"$notes/.mandua/session"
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
window=$(xdotool search --onlyvisible --class mandua-gui | head -n 1)
xdotool windowactivate --sync "$window"
resize 1280 760



grab() {
  import -window root -crop "$2" +repage -depth 8 "rgb:$notes/$1"
}

# Does something and undoes it with keys, until a picture of an area on the way is
# like neither end. A busy computer may skip all that is between.
moves() {
  what=$1 area=$2 there=$3 back=$4
  xdotool mousemove 700 600
  sleep 0.5
  grab before "$area"
  xdotool key --delay 0 "$there"
  sleep 0.8
  grab after "$area"
  cmp -s "$notes/before" "$notes/after" && fail "$what: nothing changed"
  xdotool key --delay 0 "$back"
  sleep 0.8
  grab again "$area"
  cmp -s "$notes/before" "$notes/again" || fail "$what: not as before"
  seen=
  for try in 1 2 3 4 5 6 7 8 9 10; do
    xdotool key --delay 0 "$there"
    for picture in 1 2 3; do
      grab "way$picture" "$area"
    done
    sleep 0.5
    grab now "$area"
    cmp -s "$notes/after" "$notes/now" || fail "$what: it ends elsewhere"
    for picture in 1 2 3; do
      cmp -s "$notes/way$picture" "$notes/before" ||
        cmp -s "$notes/way$picture" "$notes/after" || seen=yes
    done
    xdotool key --delay 0 "$back"
    sleep 0.5
    [ -z "$seen" ] || return 0
  done
  fail "$what: no motion was seen"
}

shot start
moves "a tab" 400x36+280+62 ctrl+shift+Prior ctrl+shift+Next

# A new pane comes in from the left, where the pane it was split from is:
# on the way its place looks like neither the note alone nor the split.
seen=
for try in 1 2 3 4 5 6; do
  grab before 400x200+850+70
  xdotool key --delay 0 ctrl+backslash
  for picture in 1 2 3 4 5 6 7 8; do
    grab "way$picture" 400x200+850+70
  done
  sleep 0.5
  grab after 400x200+850+70
  cmp -s "$notes/before" "$notes/after" && fail "the new pane is elsewhere"
  for picture in 1 2 3 4 5 6 7 8; do
    cmp -s "$notes/way$picture" "$notes/before" ||
      cmp -s "$notes/way$picture" "$notes/after" || seen=yes
  done
  shot split
  # Closing its only tab closes the pane, and the note comes back as a tab.
  key ctrl+w
  sleep 0.4
  key ctrl+shift+t
  sleep 0.4
  [ -z "$seen" ] || break
done
[ -n "$seen" ] || fail "a new pane: no motion was seen"

# Commands and keys do not wait for it: one after another, and typing meanwhile.
key ctrl+Home
xdotool key --delay 0 ctrl+backslash
xdotool type --delay 10 "abcdefghijklmnopqrstuvwxyz"
xdotool key --delay 0 ctrl+s
eventually grep -rq 'vwxyz' "$notes" --include='*.md'
xdotool key --delay 0 ctrl+w ctrl+shift+t ctrl+backslash ctrl+shift+Prior ctrl+w
sleep 0.8
shot end

key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
echo "gui motion test passed"
