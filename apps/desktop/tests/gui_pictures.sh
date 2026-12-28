#!/bin/sh
# Edits a note with diagrams and an image on a virtual X server.
# Usage: xvfb-run gui_pictures.sh <mandua-gui> <screenshot-directory>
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
  echo "gui pictures test: $1" >&2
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

# Counts the pixels of an area that differ between two screenshots.
changed() {
  compare -metric AE -extract "$3" "$shots/$1.png" "$shots/$2.png" null: \
    2>&1 | cut -d' ' -f1 || true
}

differ() {
  [ "$(changed "$1" "$2" "$3")" -gt "$4" ] || fail "$5"
}

mkdir -p "$shots" "$notes/.mandua"
mkdir -p "$notes/assets"
convert -size 300x120 gradient:'#4a90ff'-'#a066ff' "$notes/assets/banner.png"
openbox >/dev/null 2>&1 &
wm=$!
sleep 0.5
printf 'Note\nNote\n' >"$notes/.mandua/session"
paragraph() {
  printf 'Paragraph %d is long enough to be wrapped, as it goes on and on ' "$1"
  printf 'until there is no more room for it in the column of the note.\n\n'
}
{
  printf 'First line\n\n'
  printf 'Line above\n```mermaid\nflowchart LR\n'
  printf '  A[Write a note] --> B{Connected?}\n  B -->|yes| C[(Server)]\n'
  printf '  B -->|no| D[Keep it here]\n```\nLine below\n\n'
  printf '![A banner](assets/banner.png)\n\n'
  for i in $(seq 30); do paragraph "$i"; done
  printf '```mermaid\nsequenceDiagram\n  App->>Server: What changed?\n```'
} >"$notes/Note.md"
cp "$notes/Note.md" "$notes/before"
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
sleep 1

text=800x560+390+140
saved() {
  key ctrl+s
  sleep 0.2
}
unchanged() {
  saved
  cmp "$notes/Note.md" "$notes/before" || fail "$1"
}
# Undoes everything.
restore() {
  for _ in $(seq "$1"); do xdotool key ctrl+z; done
  sleep 0.2
  unchanged "undo did not restore the note after $2"
}
equal() {
  [ "$(changed "$1" "$2" "$3")" -le "$4" ] ||
    fail "$5: $(changed "$1" "$2" "$3")"
}

key ctrl+Home
shot rest

# From above, the cursor enters at the start, and the lines above stay.
key Down Down Down
shot entered
differ rest entered "$text" 20000 "the source did not show"
equal rest entered 800x60+390+130 100 "the text above moved"
key ctrl+Home
shot left
equal rest left "$text" 100 "the picture did not come back"

# From below, it enters at the end.
xdotool mousemove 430 455 click 1
sleep 0.4
shot below
key Up Up End
xdotool type "Z"
saved
grep -q '^  B -->|no| D\[Keep it here\]Z$' "$notes/Note.md" ||
  fail "the cursor did not enter from below"
sleep 0.4
shot mistake
restore 3 "typing"
sleep 0.4

# A mistake keeps the last picture; a correct change draws a new one.
key Up End
xdotool type --delay 40 " --> Z[New]"
sleep 0.6
shot typed
differ mistake typed "$text" 2000 "the diagram was not drawn again"
restore 15 "drawing"

# Erasing the line break beside a picture would break its code block.
key ctrl+Home
xdotool mousemove 430 455 click 1
sleep 0.3
key Home BackSpace
unchanged "Backspace changed a picture"
key ctrl+Home
key Down Down End Delete
unchanged "Delete changed a picture"

# A selection that ends on a picture takes all of it.
key ctrl+Home
xdotool mousemove 420 200 mousedown 1 mousemove 450 230 mousemove 500 300 mousemove 520 340
sleep 0.2
xdotool mouseup 1
sleep 0.4
shot selected
key Delete
saved
grep -c mermaid "$notes/Note.md" | grep -qx 1 || fail "part of a diagram stayed"
[ "$(grep -c '^```' "$notes/Note.md")" -eq 2 ] || fail "a fence stayed"
restore 2 "deleting"
key ctrl+Home

# Its own window.
xdotool mousemove 700 300 keydown ctrl click 1 keyup ctrl
eventually xdotool search --onlyvisible --name '^Diagram 1 of 2$'
key Escape
sleep 0.3

# Scrolling moves everything by the same distance.
key ctrl+Home
xdotool mousemove 1000 600
previous=
for step in 1 2 3 4 5 6 7; do
  xdotool click 5
  sleep 0.3
  import -window root "$shots/wheel-$step.png"
  if [ -n "$previous" ]; then
    convert "$shots/wheel-$previous.png" -crop 850x480+300+230 +repage "$shots/a.png"
    convert "$shots/wheel-$step.png" -crop 850x480+300+150 +repage "$shots/b.png"
    equal a b 850x480+0+0 100 "step $step did not scroll smoothly"
  fi
  previous=$step
done

# At the very end of the note.
key ctrl+End
shot end
key ctrl+Home

# Narrower, the picture is drawn again to fit.
resize 800 760
sleep 1
shot narrow
resize 1280 760
sleep 1
shot wide
equal rest wide "$text" 100 "the size was not restored"

# Without live preview there is only source.
key ctrl+shift+p
xdotool type --delay 40 "Toggle Live Preview"
sleep 0.3
key Return
sleep 0.3
shot source
differ rest source "$text" 20000 "the source did not show"
key ctrl+shift+p
xdotool type --delay 40 "Toggle Live Preview"
sleep 0.3
key Return
sleep 0.5
shot again
equal rest again "$text" 100 "the pictures did not come back"

# Vim goes through the lines.
key ctrl+shift+p
xdotool type --delay 40 "vim"
sleep 0.3
key Return
key g g j j j j
shot vim
key j j j j j k k
key A
xdotool type "Z"
key Escape
saved
grep -q '^  B -->|no| D\[Keep it here\]Z$' "$notes/Note.md" ||
  fail "Vim did not go up into the diagram"
key u
unchanged "undo of Vim did not restore the note"

key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
cmp "$notes/Note.md" "$notes/before" || fail "the note changed"
echo "gui pictures test passed"
