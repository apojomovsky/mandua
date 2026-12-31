#!/bin/sh
# Finds notes with Ctrl+P in the real application under a virtual X server.
# Usage: xvfb-run gui_finder.sh <mandua-gui> <screenshot-directory>
set -eu

app=$1
shots=$2
work=$(mktemp -d)
notes=$work/notes
pid=
wm=
cleanup() {
  [ -z "$pid" ] || kill -9 "$pid" 2>/dev/null || true
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  rm -rf -- "$work"
}
trap cleanup EXIT

fail() {
  echo "gui finder test: $1" >&2
  import -window root "$shots/failure-finder.png" || true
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

mkdir -p "$shots" "$notes/projects" "$notes/música"
printf '# Road map\n\n- [x] Sync\n- [ ] Finder\n' >"$notes/projects/Road map.md"
printf 'nana\n' >"$notes/música/Canción.md"
{
  printf '# Trip\n\n'
  seq -f 'Day %g' 1 200
  printf 'On the old map, a road.\n'
  seq -f 'Later %g' 1 100
} >"$notes/Trip.md"
. "$(dirname "$0")/window_manager.sh"
# It starts at the notes, and not at the home.
grep -qs start_home "$notes/.mandua/settings" || {
  mkdir -p "$notes/.mandua"
  echo 'start_home=off' >>"$notes/.mandua/settings"
}
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
sleep 1

# Accents do not matter.
key ctrl+p
text "cancion"
key Return
text "A"
key ctrl+s
eventually grep -q '^Anana$' "$notes/música/Canción.md"

# The best name is chosen, whatever follows it.
key ctrl+p
text "map road"
shot 1-names
key Return
text "B"
key ctrl+s
eventually grep -q '^B# Road map$' "$notes/projects/Road map.md"

# Back and forth between two notes.
key ctrl+p
shot 2-recent
key Return
text "C"
key ctrl+s
eventually grep -q 'C' "$notes/música/Canción.md"

# Text opens where it was found.
key ctrl+p
text "map road"
key Down
shot 3-text
key Return
shot 4-opened
text "D"
key ctrl+s
eventually grep -q '^On the old Dmap, a road.$' "$notes/Trip.md"
[ ! -e "$notes/map road.md" ] || fail "a note was created"

# Notes and commands, each with its key, going to and fro in the same box.
key ctrl+p
text "zz"
key ctrl+shift+p
text "duplnote"
shot 5-commands
key Return
eventually test -e "$notes/Trip copy.md"
key ctrl+w
key F1
text "zz"
key ctrl+p
text "trip"
key Return
key ctrl+shift+p ctrl+shift+p
sleep 0.3
[ "$(xdotool search --onlyvisible --name '^Quick open$' | wc -l)" -eq 0 ] ||
  fail "the same key does not close it"

# A click outside closes it and does nothing else: the cursor stays.
key ctrl+p
text "unwanted"
xdotool mousemove 800 700 click 1
sleep 0.4
shot 6-outside
text "E"
key ctrl+s
eventually grep -q '^On the old DEmap, a road.$' "$notes/Trip.md"
[ ! -e "$notes/unwanted.md" ] || fail "a click outside created a note"

# Up from the first row reaches the last, which creates.
key ctrl+p
text "new idea"
key Up Return
eventually test -f "$notes/new idea.md"

# Notes that only the end of a long name, or their folder, tells apart.
long="A long name that three notes share except for how it ends"
for folder in work home trips/2026 trips/2027 .; do
  mkdir -p "$notes/$folder"
  printf 'about quinces\n\n[[Trip]]\n' >"$notes/$folder/Notes.md"
done
for end in one two three; do echo "about pears" >"$notes/$long $end.md"; done
for note in work/Notes home/Notes trips/2026/Notes "$long two" "$long three"; do
  key ctrl+p
  text "$note"
  key Return
  key ctrl+Return
done
shot 7-tabs
key ctrl+p
text "quinces"
sleep 0.5
shot 8-text-results
key Escape
key ctrl+p
text "a long name"
shot 9-long
key Escape
key ctrl+p
text "trip"
key Return ctrl+shift+b
xdotool mousemove 120 200
sleep 1.5
shot 10-backlinks
key ctrl+p
text "new idea"
key Return

key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
[ "$(head -n 1 "$notes/.mandua/recent")" = "new idea" ] ||
  fail "recent notes were not kept"
# Finding in a note marks every match, and replaces them all as one step.
printf 'Uno Río\r\nel río y el RÍO\n\n\ttab río' >"$notes/Rivers.md"
cp "$notes/Rivers.md" "$notes/before"
"$app" "$notes" &
pid=$!
eventually xdotool search --onlyvisible --class mandua-gui
sleep 1
key ctrl+p
text "Rivers"
key Return
key ctrl+f
text "el"
shot 20-find
key ctrl+h
key ctrl+a
text "r"
key Tab
text "Rrr"
shot 21-replace
key Return
key Escape ctrl+s
# The one that was selected, and no other.
eventually grep -q 'el Rrrío y el RÍO' "$notes/Rivers.md"
[ "$(grep -o 'Rrr' "$notes/Rivers.md" | wc -l)" = 1 ] || fail "more than one was replaced"
key ctrl+z ctrl+s
eventually cmp "$notes/Rivers.md" "$notes/before"
key ctrl+h
key Tab
key ctrl+Return
shot 22-replaced
key Escape ctrl+s
eventually grep -q 'el Rrrío y el RrrÍO' "$notes/Rivers.md"
[ "$(grep -o 'Rrr' "$notes/Rivers.md" | wc -l)" = 4 ] || fail "not all were replaced"
key ctrl+z ctrl+s
eventually cmp "$notes/Rivers.md" "$notes/before"
# From reading, and back to it.
key alt+p
sleep 1
shot 23-reading
key ctrl+f
shot 24-from-reading
key Escape
sleep 0.5
shot 25-reading-again
page() {
  convert "$shots/$1.png" -crop 640x600+280+105 +repage rgb:- | cksum
}
# The button of the view that is shown is lit at once.
button() {
  convert "$shots/$1.png" -crop 32x32+863+68 +repage rgb:- | cksum
}
[ "$(button 22-replaced)" != "$(button 23-reading)" ] || fail "the button of reading is not lit"
[ "$(button 22-replaced)" = "$(button 24-from-reading)" ] || fail "the button of reading stays lit"
[ "$(page 23-reading)" = "$(page 25-reading-again)" ] || fail "it did not go back to reading"
[ "$(page 23-reading)" != "$(page 24-from-reading)" ] || fail "finding did not show the source"

key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
echo "gui finder test passed"
