#!/bin/sh
# Reads a note with diagrams under a virtual X server, opens one and zooms it.
# Usage: xvfb-run gui_diagrams.sh <mandua-gui> <screenshot-directory>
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
  echo "gui diagrams test: $1" >&2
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
openbox >/dev/null 2>&1 &
wm=$!
sleep 0.5
printf 'Note\nNote\n' >"$notes/.mandua/session"
cat >"$notes/Note.md" <<'END'
# Diagrams

```mermaid
flowchart LR
  A[Write a note] --> B{Connected?}
  B -->|yes| C[(Server)]
  B -->|no| D[Keep it here]
```

Text between them.

```mermaid
sequenceDiagram
  App->>Server: What changed?
  Server-->>App: Two notes
```

```mermaid
flowchart LR
  A[ --> B
```
END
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

note=900x560+320+130
xdotool mousemove 700 400 click 1
shot source
key alt+p
shot reading
differ source reading $note 20000 "the reading view did not show"

# Clicking the first one opens it, and it goes away with Esc.
xdotool mousemove 780 260
sleep 0.2
xdotool click 1
eventually xdotool search --onlyvisible --name '^Diagram 1 of 3$'
shot open
xdotool mousemove 640 400 click 4 click 4
sleep 0.3
shot zoomed
differ open zoomed 1000x500+140+120 5000 "the wheel did not zoom"
xdotool mousemove 640 400 mousedown 1 mousemove 700 430 mousemove 760 460 mouseup 1
shot moved
differ zoomed moved 1000x500+140+120 5000 "dragging did not move it"
key 0
shot fitted
[ "$(changed open fitted 1000x500+140+120)" -lt 500 ] || fail "0 did not fit it"
key Tab
eventually xdotool search --onlyvisible --name '^Diagram 2 of 3$'
shot second
key Tab
eventually xdotool search --onlyvisible --name '^Diagram 3 of 3$'
shot broken
key Escape
sleep 0.3
xdotool search --onlyvisible --name '^Diagram ' >/dev/null 2>&1 &&
  fail "Esc did not close it"

# The colours follow the theme.
key ctrl+shift+p
xdotool type --delay 40 "Toggle Light Theme"
key Return
shot light
differ reading light $note 100000 "the theme did not change"
kill -0 "$pid" 2>/dev/null || fail "the app ended"
echo "gui diagrams test passed"
