#!/bin/sh
# Checks on a virtual X server that reading a note looks like editing it, and that
# switching between both keeps the place.
# Usage: xvfb-run gui_reading.sh <mandua-gui> <screenshot-directory>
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
  echo "gui reading test: $1" >&2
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

shot() {
  sleep 0.3
  import -window root "$shots/$1.png"
}

# Counts the pixels of an area that differ between two screenshots.
changed() {
  compare -metric AE -extract "$3" "$shots/$1.png" "$shots/$2.png" null: \
    2>&1 | cut -d' ' -f1 || true
}

differ() {
  [ "$(changed "$1" "$2" "$3")" -gt "$4" ] || fail "$5"
}

mkdir -p "$shots" "$notes/.mandua"
openbox >/dev/null 2>&1 &
wm=$!
sleep 0.5
printf 'Note\nNote\n' >"$notes/.mandua/session"
{
  printf '# Title\n\n## Subtitle\n\nSome text with\ntwo lines and a [link](Other.md).\n\n'
  printf -- '- first\n- second\n\n---\n\n'
  for i in $(seq 60); do
    printf 'Paragraph %d is long enough to be wrapped, as it goes on and on ' "$i"
    printf 'until there is no more room for it in the column of the note.\n\n'
  done
  printf 'The end'
} >"$notes/Note.md"
cp "$notes/Note.md" "$notes/before"
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
window=$(xdotool search --onlyvisible --class mandua-gui | head -n 1)
xdotool windowactivate --sync "$window"
# The app may still be giving the window its own size.
sized() {
  xdotool windowsize "$window" 1280 760
  sleep 0.5
  xdotool getwindowgeometry "$window" | grep -q 'Geometry: 1280x'
}
sleep 0.5
eventually sized
sleep 0.5
sized || fail "the window does not keep its size"
xdotool mousemove 700 400 click 1
# Without the cursor, which would show the symbols of its line.
key ctrl+End
xdotool mousemove 700 400 click --repeat 60 --delay 10 4
sleep 1
# The column, without the bar with formats and the scroll bar.
area=800x560+390+140

shot editing
key alt+p
shot reading
same() {
  [ "$(changed "$1" "$2" "$area")" -lt "$3" ] || fail "$4: $(changed "$1" "$2" "$area")"
}
same editing reading 3000 "the text moved when reading it"

# From the middle of the note, there and back.
key alt+p
xdotool mousemove 700 400 click --repeat 20 --delay 30 5
sleep 1
shot middle
key alt+p
shot middle-reading
differ reading middle-reading "$area" 5000 "reading started at the top"
same middle middle-reading 3000 "reading started at another place"
key alt+p
shot middle-again
same middle middle-again 200 "the editor lost its place"
key alt+p
xdotool mousemove 700 400 click --repeat 10 --delay 30 5
sleep 1
shot further-reading
key alt+p
shot further
differ middle further "$area" 5000 "the editor stayed where it was"
same further further-reading 3000 "the editor went to another place"

# Both beside each other.
key ctrl+k
key v
# Both are laid out again, which takes longer on a busy computer.
sleep 1.5
shot beside
convert "$shots/beside.png" -crop 400x600+310+130 +repage "$shots/left.png"
convert "$shots/beside.png" -crop 400x600+807+130 +repage "$shots/right.png"
same_side=$(changed left right 400x600+0+0)
[ "$same_side" -lt 3000 ] || fail "both sides show another place: $same_side"

key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
cmp "$notes/Note.md" "$notes/before" || fail "reading changed the note"
echo "gui reading test passed"
