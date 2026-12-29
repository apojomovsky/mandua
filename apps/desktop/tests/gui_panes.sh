#!/bin/sh
# Splits panes with the mouse under a virtual X server and checks the layout
# that the application saves.
# Usage: xvfb-run gui_panes.sh <mandua-gui> <screenshot-directory> <part>
# The parts are independent: split, sidebar, drop, restore and many.
set -eu

app=$1
shots=$2
part=$3
notes=$(mktemp -d)
pid=
wm=
compositor=
cleanup() {
  [ -z "$pid" ] || kill -9 "$pid" 2>/dev/null || true
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  [ -z "$compositor" ] || kill "$compositor" 2>/dev/null || true
  rm -rf -- "$notes"
}
trap cleanup EXIT

fail() {
  echo "gui panes test: $1" >&2
  import -window root "$shots/failure-$part.png" || true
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
  sleep 0.3
}

shot() {
  import -window root "$shots/$1.png"
}

# Starts with a session whose lines are the arguments.
start() {
  mkdir -p "$notes/.mandua"
  printf '%s\n' "$@" >"$notes/.mandua/session"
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
  sleep 0.5
  xdotool windowmove "$window" 0 20
  sleep 0.7
}

# Quits and compares the saved session with the remaining arguments.
expect() {
  what=$1
  shift
  key ctrl+q
  wait "$pid" || fail "$what: application exited with an error"
  pid=
  printf '%s\n' "$@" >"$notes/expected"
  diff -u "$notes/expected" "$notes/.mandua/session" >&2 || fail "$what"
}

# Moves the pointer in steps, as a hand would, from one point to another.
press() {
  xdotool mousemove "$1" "$2"
  sleep 0.1
  xdotool mousedown 1
  sleep 0.1
  for step in 1 2 3 4 5 6; do
    xdotool mousemove $(($1 + ($3 - $1) * step / 6)) \
      $(($2 + ($4 - $2) * step / 6))
    sleep 0.04
  done
  sleep 0.2
}

# Checks the highlight: the pixel is tinted, and another one is not.
highlighted() {
  import -window root "$notes/screen.png"
  tinted=$(convert "$notes/screen.png" -format "%[pixel:p{$1,$2}]" info:)
  plain=$(convert "$notes/screen.png" -format "%[pixel:p{$3,$4}]" info:)
  [ "$tinted" != "$plain" ] || fail "no highlight at $1,$2"
}

release() {
  xdotool mouseup 1
  sleep 0.5
}

# Held as long as a quick tap by hand.
escape() {
  xdotool keydown Escape
  sleep 0.06
  xdotool keyup Escape
  sleep 0.2
}

drag() {
  press "$@"
  release
}

mkdir -p "$shots"
. "$(dirname "$0")/window_manager.sh"
# GTK paints differently under a compositor; "split" runs without one.
if [ "$part" != split ]; then
  python3 "$(dirname "$0")/fake_compositor.py" &
  compositor=$!
  sleep 0.5
fi
for note in alpha beta delta gamma; do
  printf '# %s\n\nText of %s.\n' "$note" "$note" >"$notes/$note.md"
done

# Screen positions: tabs are 110 pixels wide from x=281, at y=99; the text
# area spans 281-1267 by 117-746; sidebar rows start at y=132, 28 pixels apart.
tab1=334 tab2=444 tab3=554 tab4=664 tabs=99

split() {
  start alpha beta gamma delta delta
  press $tab4 $tabs 1050 430
  shot 01-highlight
  highlighted 1150 600 500 600
  release
  shot 02-columns
  drag $tab3 $tabs 1000 700
  shot 03-nested
  expect "nested split" \
    ".columns 500" ".tabs" alpha beta beta \
    ".rows 500" ".tabs" delta delta ".tabs" gamma gamma ".focused gamma"

  # Left and top, and the last tab of a pane closes it.
  start alpha beta gamma gamma
  drag $tab3 $tabs 320 430
  drag 850 $tabs 1000 720
  shot 04-left-bottom
  expect "left and bottom" \
    ".columns 500" ".tabs" gamma gamma \
    ".rows 500" ".tabs" beta beta ".tabs" alpha alpha ".focused alpha"

  start alpha beta beta
  drag $tab2 $tabs 774 144
  key ctrl+w
  expect "closing the last tab of a pane" alpha alpha
}

sidebar() {
  # Notes from the sidebar: a new one, then one that is already open.
  start alpha alpha
  press 60 188 1200 430
  shot 05-sidebar
  highlighted 1150 600 500 600
  release
  drag 60 160 1200 430
  expect "dropping sidebar notes" \
    ".columns 500" ".tabs" alpha alpha \
    ".columns 500" ".tabs" delta delta ".tabs" beta beta ".focused beta"

  # A cancelled drag and drops without effect change nothing.
  start alpha beta beta
  press $tab2 $tabs 1200 430
  escape
  release
  drag $tab2 $tabs 774 430
  expect "cancelled drag" alpha beta beta
  start alpha alpha
  drag $tab1 $tabs 1200 430
  press 60 132 1200 430
  escape
  release
  expect "a lone tab cannot split its pane" alpha alpha
}

drop() {
  # Reordering in the strip, and dropping before a tab of another pane.
  start .columns\ 500 .tabs alpha beta alpha .tabs gamma gamma .focused\ alpha
  drag $tab1 $tabs 460 $tabs
  expect "reordering" \
    ".columns 500" ".tabs" beta alpha alpha ".tabs" gamma gamma ".focused alpha"
  start .columns\ 500 .tabs alpha beta beta .tabs gamma gamma .focused\ beta
  drag $tab2 $tabs 830 $tabs
  expect "dropping on a tab" \
    ".columns 500" ".tabs" alpha alpha ".tabs" beta gamma beta ".focused beta"
}

restore() {
  # The same arrangement comes back, and typing goes to the focused note.
  start .columns\ 500 .tabs alpha beta beta \
    .rows\ 500 .tabs delta delta .tabs gamma gamma .focused\ gamma
  key ctrl+End
  xdotool type --delay 30 "typed"
  drag 850 $tabs 500 430
  expect "joining a pane" \
    ".columns 500" ".tabs" alpha beta delta delta ".tabs" gamma gamma \
    ".focused delta"
  grep -q typed "$notes/gamma.md" || fail "the restored pane had no focus"

  # Dividers: dragging moves them and a double click centres them.
  start .columns\ 500 .tabs alpha alpha .tabs beta beta .focused\ beta
  drag 774 430 528 430
  shot 06-divider
  key ctrl+q
  wait "$pid" || fail "application exited with an error"
  pid=
  share=$(sed -n 's/^\.columns //p' "$notes/.mandua/session")
  [ "$share" -ge 240 ] && [ "$share" -le 260 ] ||
    fail "divider: expected about 250, got $share"
  start .columns\ 250 .tabs alpha alpha .tabs beta beta .focused\ beta
  xdotool mousemove 528 430
  sleep 0.2
  xdotool click --repeat 2 --delay 80 1
  sleep 0.3
  expect "centring a divider" \
    ".columns 500" ".tabs" alpha alpha ".tabs" beta beta ".focused beta"

  # F6 goes to the next pane, and from the last one to the first.
  start .columns\ 500 .tabs alpha alpha .tabs beta beta .focused\ beta
  key F6
  xdotool type --delay 30 "first"
  expect "going to the next pane" \
    ".columns 500" ".tabs" alpha alpha ".tabs" beta beta ".focused alpha"
  grep -q first "$notes/alpha.md" || fail "F6 did not move the focus"

  # Missing notes and the panes they leave empty are dropped.
  start .columns\ 500 .tabs gone gone .tabs beta beta .focused\ gone
  expect "restoring missing notes" beta beta
}

# How much of the shown tab is on the screen.
tab() {
  import -window root "$notes/screen.png"
  convert "$notes/screen.png" -crop 986x36+281+81 +repage -fill black \
    +opaque '#2a2627' -fill white -opaque '#2a2627' -format '%[fx:mean*w*h]' info:
}

shown() {
  sleep 0.4
  [ "$(tab | cut -d. -f1)" -gt 1200 ] || fail "the shown tab is hidden: $1"
}

many() {
  mkdir -p "$notes/zz"
  printf 'inner\n' >"$notes/zz/inner.md"
  names=
  for i in 01 02 03 04 05 06 07 08 09 10 11 12 13 14; do
    printf 'x\n' >"$notes/note$i.md"
    names="$names note$i"
  done
  # shellcheck disable=SC2086
  start $names note14
  shot 07-last-tab
  shown "when starting"
  key alt+1
  shown "the first"
  key alt+9
  shown "the ninth"
  resize 700 500
  shot 08-narrow
  shown "in a narrow window"
  resize 1280 760
  sleep 0.3
  key ctrl+shift+Tab ctrl+shift+Tab
  shown "two before it"

  # Arrows fold, enter and leave folders.
  key ctrl+shift+e
  key Home Left Down Return
  key ctrl+q
  wait "$pid" || fail "application exited with an error"
  pid=
  [ "$(tail -n 1 "$notes/.mandua/session")" != zz/inner ] || fail "Left did not fold"
  start alpha alpha
  key ctrl+shift+e
  key Home Left
  shot 09-folded
  key Right Right
  shot 10-entered
  key Return
  key ctrl+q
  wait "$pid" || fail "application exited with an error"
  pid=
  [ "$(tail -n 1 "$notes/.mandua/session")" = zz/inner ] ||
    fail "Right did not enter the folder: $(tail -n 1 "$notes/.mandua/session")"
}

case $part in
  split | sidebar | drop | restore | many) "$part" ;;
  *) fail "unknown part $part" ;;
esac
