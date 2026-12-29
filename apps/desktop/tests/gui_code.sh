#!/bin/sh
# Shows programs in both themes, while editing and when reading, and looks for
# the colour of each piece.
# Usage: xvfb-run gui_code.sh <mandua-gui> <screenshot-directory>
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
  echo "gui code test: $1" >&2
  import -window root "$shots/failure.png" || true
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
  sleep 0.2
}

shot() {
  sleep 0.5
  import -window root "$shots/$1.png"
}

# The letters of a colour in a picture, by the points that are only of it.
has() {
  points=$(convert "$shots/$1.png" -crop 700x640+300+100 +repage -fill black \
    +opaque "$2" -fill white -opaque "$2" -format '%[fx:mean*w*h]' info:)
  [ "${points%.*}" -ge 15 ] || fail "$1 has not enough of $2: $points"
}

mkdir -p "$shots" "$notes/.mandua"
cat >"$notes/Note.md" <<'NOTE'
Some commands and programs:

```bash
if [ -f "$HOME/list" ]; then sort -n 'my list'; fi  # by number
```

```python
@cache
def total(prices, tax=0.21):
    """Adds the tax."""
    return sum(prices) * (1 + tax) if prices else None  # nothing
```

```json
{"name": "Ana", "age": 34, "admin": true}
```

```
if nothing says "what it is" 12
```
NOTE
. "$(dirname "$0")/window_manager.sh"

# Opens the note with a theme and looks for its colours.
look() {
  theme=$1
  shift
  printf 'start_home=off\nlight=%s\n' "$([ "$theme" = light ] && echo on || echo off)" >"$notes/.mandua/settings"
  "$app" "$notes" &
  pid=$!
  eventually xdotool search --onlyvisible --class mandua-gui
  window=$(xdotool search --onlyvisible --class mandua-gui | head -n 1)
  xdotool windowactivate --sync "$window"
  resize 1100 760
  sleep 0.5
  shot "$theme-editing"
  key alt+p
  shot "$theme-reading"
  for colour in "$@"; do
    has "$theme-editing" "$colour"
    has "$theme-reading" "$colour"
  done
  key ctrl+q
  wait "$pid" || fail "application exited with an error"
  pid=
}

look dark '#a3c0f2' '#8fce9b' '#deb47f'
look light '#2d5fae' '#1f673f' '#7d4a0d'
echo "gui code test passed"
