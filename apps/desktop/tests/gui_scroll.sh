#!/bin/sh
# Checks on a virtual X server that the wheel scrolls by pixels, not by lines.
# Usage: xvfb-run gui_scroll.sh <mandua-gui> <screenshot-directory>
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
  echo "gui scroll test: $1" >&2
  exit 1
}

shot() {
  import -window root "$shots/$1.png"
}

# Fails unless an area shows in one picture what is 80 pixels lower in another.
# Usage: moved <what> <before> <after> <width> <height> <x> <y>
moved() {
  convert "$shots/$2.png" -crop "${4}x$5+$6+$(($7 + 80))" +repage "$shots/a.png"
  convert "$shots/$3.png" -crop "${4}x$5+$6+$7" +repage "$shots/b.png"
  [ "$(identify -format %k "$shots/a.png")" -gt 8 ] || fail "$1: nothing there"
  cmp -s "$shots/a.png" "$shots/b.png" ||
    compare -metric AE "$shots/a.png" "$shots/b.png" null: 2>/dev/null ||
    fail "$1: a step of the wheel is not 80 pixels"
}

mkdir -p "$notes/.mandua" "$shots"
{
  echo "# Long"
  for i in $(seq 1 200); do printf '\nLine %s with **bold** text\n' "$i"; done
  # One paragraph taller than the window.
  printf '\n'
  for i in $(seq 1 900); do printf 'word%s ' "$i"; done
  echo
} >"$notes/a.md"
{
  printf '# Far\n\n[[#The place]]\n'
  for i in $(seq 1 80); do printf '\nFiller %s\n' "$i"; done
  printf '\nHere is the needle, see [[a]]\n'
  for i in $(seq 1 80); do printf '\nMore %s\n' "$i"; done
  printf '\n## The [place](n10.md)\n'
  for i in $(seq 1 80); do printf '\nLast %s\n' "$i"; done
} >"$notes/z.md"
for i in $(seq 10 70); do echo "x" >"$notes/n$i.md"; done
printf 'a\na\n' >"$notes/.mandua/session"

. "$(dirname "$0")/window_manager.sh"
# It starts at the notes, and not at the home.
grep -qs start_home "$notes/.mandua/settings" || {
  mkdir -p "$notes/.mandua"
  echo 'start_home=off' >>"$notes/.mandua/settings"
}
"$app" "$notes" &
pid=$!
tries=50
until xdotool search --onlyvisible --class mandua-gui >/dev/null 2>&1; do
  tries=$((tries - 1))
  [ "$tries" -gt 0 ] || fail "the window did not open"
  sleep 0.1
done
sleep 1.5

# The focus stays in the search field, so no cursor shows in the note.
xdotool mousemove 100 74 click 1
xdotool mousemove 700 400
sleep 0.5
shot 1-start
xdotool click 5
sleep 0.6
shot 2-editor
moved "editor" 1-start 2-editor 500 400 340 200
# Steps add up while gliding, and lead back to the same place.
xdotool click --repeat 4 --delay 20 5
sleep 0.6
xdotool click --repeat 4 --delay 20 4
sleep 0.6
shot 3-back
moved "editor, back" 1-start 3-back 500 400 340 200

# A click finds the text where it shows, between lines too.
xdotool mousemove 700 404 click 1
sleep 0.3
xdotool key End
xdotool type --delay 30 "!"
xdotool key ctrl+s
sleep 0.5
wanted=$(grep -c "" "$notes/a.md")
line=$(grep -n '!$' "$notes/a.md" | cut -d: -f1)
[ "$line" = 13 ] || fail "typed on line ${line:-none}, not where the click was"
[ "$wanted" = 403 ] || fail "lines were lost"
shot 4-typed

xdotool mousemove 100 400
sleep 0.3
xdotool click 5
sleep 0.6
xdotool mousemove 700 119
sleep 0.3
shot 5-list
moved "sidebar" 4-typed 5-list 120 400 40 200

xdotool key alt+p
sleep 0.8
xdotool mousemove 700 400
sleep 0.2
shot 6-reader
xdotool click 5
sleep 0.6
shot 7-reader
moved "formatted text" 6-reader 7-reader 500 400 340 200
xdotool click 1 key End
sleep 0.6
shot 8-end
xdotool key Home
sleep 0.6
shot 9-home
cmp -s "$shots/8-end.png" "$shots/9-home.png" && fail "End and Home do nothing"

# A place shows if a colour does, which nothing else around has.
# What is found shows, from the formatted text too, and a third from the top.
selection="#553028"
link="#a3c0f2"
found() {
  colour=${4:-$selection}
  sleep 0.6
  shot "$1"
  # Rows of the note, without the tabs above and the bar to search below.
  place=$(convert "$shots/$1.png" -crop 800x560+300+130 +repage \
    -fill black +opaque "$colour" -fill white -opaque "$colour" \
    -format '%@' info: | cut -d+ -f3)
  { [ "$place" -gt "$2" ] && [ "$place" -lt "$3" ]; } ||
    fail "$1: what was found is at ${place:-nowhere}"
}
xdotool key ctrl+f
sleep 0.5
xdotool type --delay 30 "Line 150 with"
found 10-found 90 270
xdotool key ctrl+a
xdotool type --delay 30 "word700 "
found 11-wrapped 90 270
# Backward, and around the beginning.
xdotool key ctrl+a
xdotool type --delay 30 "Line 60 with"
found 12-around 90 270
xdotool key ctrl+a
xdotool type --delay 30 "with"
for _ in $(seq 1 30); do xdotool key --delay 20 shift+Return; done
found 14-backward 0 540

# A result of the text, a link to a heading and a backlink open at their place,
# in the source and in the formatted text.
open_far() {
  xdotool key ctrl+p
  sleep 0.4
  xdotool type --delay 30 "$1"
  sleep 0.8
  xdotool key Return
}
xdotool key Escape
for view in source reading; do
  open_far "needle"
  found "20-$view-result" 90 270 "$link"
  # The beginning, where the link is.
  xdotool mousemove 700 400 click 1 key ctrl+Home
  if [ "$view" = source ]; then
    xdotool key Down Down Right Right Right F12
  else
    xdotool key Home
    sleep 0.6
    shot 21-link
    xdotool mousemove 390 "$(($(convert "$shots/21-link.png" -crop 800x560+300+130 \
      +repage -fill black +opaque "$link" -fill white -opaque "$link" \
      -format '%@' info: | cut -d+ -f3) + 135))" click 1
  fi
  found "22-$view-heading" 90 270 "$link"
  open_far "a"
  sleep 0.3
  xdotool key ctrl+shift+b
  sleep 0.6
  shot "23-$view-backlinks"
  xdotool mousemove 1100 143 click 1
  sleep 0.2
  xdotool key ctrl+shift+b
  found "24-$view-backlink" 90 400 "$link"
  xdotool key alt+p
  sleep 0.6
done

kill "$pid"
wait "$pid" || fail "the app did not close cleanly"
pid=
rm -f "$shots/a.png" "$shots/b.png"
echo "gui scroll test passed"
