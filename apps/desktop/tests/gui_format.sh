#!/bin/sh
# Types and clicks in the live preview under a virtual X server and checks both
# the saved notes and what is drawn.
# Usage: xvfb-run gui_format.sh <mandua-gui> <screenshot-directory>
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
  echo "gui format test: $1" >&2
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

text() {
  xdotool type --delay 40 -- "$1"
  sleep 0.2
}

click() {
  xdotool mousemove "$1" "$2"
  sleep 0.1
  xdotool click 1
  sleep 0.3
}

shot() {
  sleep 0.3
  import -window root "$shots/$1.png"
}

# Saves and compares the note with the remaining arguments, one per line.
expect() {
  what=$1
  shift
  key ctrl+s
  printf '%s\n' "$@" >"$notes/expected"
  # Notes typed here do not end in a newline.
  { cat "$notes/Note.md" && echo; } >"$notes/actual"
  diff -u "$notes/expected" "$notes/actual" >&2 || fail "$what"
}

# Runs a command by name.
command() {
  key ctrl+shift+p
  text "$1"
  key Return
}

clear() {
  key ctrl+a Delete
}

# Counts the pixels of an area that differ between two screenshots.
changed() {
  compare -metric AE -extract "$3" "$shots/$1.png" "$shots/$2.png" null: \
    2>&1 | cut -d' ' -f1 || true
}

# Tells where what is drawn in an area begins, counting from its left.
begins() {
  convert "$shots/$1.png" -crop "$2" +repage -fuzz 12% -trim \
    -format '%X' info: | tr -d +
}

mkdir -p "$shots" "$notes/.mandua"
. "$(dirname "$0")/window_manager.sh"
printf 'Note\nNote\n' >"$notes/.mandua/session"
printf 'start' >"$notes/Note.md"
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

# Centres of the buttons.
row=119
bold=497
italic=525
bullets=566
numbers=594
tasks=622
quote=691
code=719
link=747

click 700 400
clear
text "a word"
click $bold $row
text "s"
expect "bold takes the word at the cursor" "a **words**"
click $bold $row
click $italic $row
expect "bold gives way to italic" "a *words*"
click $italic $row
key ctrl+z ctrl+z ctrl+z
expect "each action is one undo step" "a **words**"

# However fast it was typed, a word goes at a time, and so does a line.
clear
text "one two"
key Return
text "three"
key Return
text "four five"
key ctrl+z
expect "undo takes away one word" "one two" "three" "four "
key ctrl+z ctrl+z
expect "undo takes away a new line" "one two" "three"
key ctrl+z ctrl+z ctrl+z
expect "undo goes on by words" "one "
key ctrl+y ctrl+y
expect "redo brings back the same steps" "one two" ""

clear
text "one"
click $bullets $row
key Return
text "two"
key Return Return
text "end"
expect "Enter continues and ends a list" "- one" "- two" "" "end"
key Up Up Tab
expect "Tab moves an item in" "- one" "  - two" "" "end"
key Tab
expect "and no further" "- one" "  - two" "" "end"
key shift+Tab
expect "Shift+Tab moves it out" "- one" "- two" "" "end"
key Home BackSpace
expect "Backspace takes the mark away" "- one" "two" "" "end"
key ctrl+z
expect "which is undone" "- one" "- two" "" "end"
key ctrl+a
click $numbers $row
expect "numbers replace bullets" "1. one" "2. two" "" "3. end"
click $quote $row
click $tasks $row
expect "quoted checklist" "> - [ ] one" "> - [ ] two" "> - [ ] " "> - [ ] end"
click $tasks $row
click $quote $row
click $code $row
expect "several lines become a block" '```' one two "" end '```'

# What follows an ended quote is outside it, in this view and in the
# formatted one; the shot is left to be looked at.
clear
text "one"
click $quote $row
key Return
text "two"
key Return Return
text "mine"
expect "what follows a quote is not part of it" "> one" "> two" "" "mine"
shot after-quote

# The same with the keys of the terminal app.
clear
text "a word"
key ctrl+t
shot format-keys
key b
text "s"
expect "Ctrl+T B is bold" "a **words**"
key ctrl+t b
clear
text "one"
key ctrl+t c
key ctrl+t x
expect "Ctrl+T C and X make a task and tick it" "- [x] one"
key ctrl+t x
key ctrl+t Escape
text "!"
expect "the next key is only a letter again" "- [ ] one!"
key ctrl+t j
text "?"
expect "a letter without a format does nothing" "- [ ] one!?"

# The buttons of what is on are marked: of the two words, only one is bold.
clear
text "- **word** plain"
xdotool mousemove 700 500
shot marks-plain
key Home Right Right Right Right Right
shot marks-bold
[ "$(changed marks-plain marks-bold 26x26+$((bold - 13))+$((row - 13)))" -gt 50 ] ||
  fail "bold is not marked in a bold word"
[ "$(changed marks-plain marks-bold 26x26+$((italic - 13))+$((row - 13)))" -eq 0 ] ||
  fail "italic changes in a bold word"
[ "$(changed marks-plain marks-bold 26x26+$((bullets - 13))+$((row - 13)))" -eq 0 ] ||
  fail "the list is not marked along its line"

clear
text "site"
click $link $row
text "https://a.org"
expect "the address goes in the brackets" "[site](https://a.org)"

# The style list opens below its button.
clear
text "Trip"
click 430 $row
key Down Down Return
key End
key Return
text "- [ ] pack"
key Return Return
text "see **bold**"
expect "a title is chosen from the list" "# Trip" "- [ ] pack" "" "see **bold**"
shot editing

# Clicking the box only changes its letter.
click 402 188
expect "clicking a box ticks it" "# Trip" "- [x] pack" "" "see **bold**"
# The text stays where it was; the line through it may begin a pixel before.
shot ticked
before=$(begins editing 200x26+411+175)
after=$(begins ticked 200x26+411+175)
[ $((before - after)) -ge -1 ] && [ $((before - after)) -le 1 ] ||
  fail "ticking a task moves its text from $before to $after"
click 402 188
expect "clicking again unticks it" "# Trip" "- [ ] pack" "" "see **bold**"

# The pointer tells what a click would do. What it is over a button is a hand.
pointer() {
  python3 "$(dirname "$0")/pointer.py"
}
over() {
  xdotool mousemove "$1" "$2"
  sleep 0.1
  xdotool mousemove_relative 1 0
  sleep 0.2
  pointer
}
key ctrl+End
text " [[Note]]"
key ctrl+Home
hand=$(over $bold $row)
bar=$(over 700 400)
[ "$hand" != "$bar" ] || fail "the pointer over a button is that over text: $hand"
[ "$(over 402 188)" = "$hand" ] || fail "no hand over a checkbox"
[ "$(over 446 188)" = "$bar" ] || fail "no bar over the text of a task"
[ "$(over 486 242)" = "$bar" ] || fail "a link is followed only with Ctrl"
shot pointers
xdotool keydown ctrl
sleep 0.3
held=$(pointer)
xdotool keyup ctrl
sleep 0.3
[ "$held" = "$hand" ] || fail "no hand over a link with Ctrl held"
[ "$(pointer)" = "$bar" ] || fail "the hand stays without Ctrl"
key ctrl+End BackSpace BackSpace BackSpace BackSpace BackSpace BackSpace BackSpace BackSpace BackSpace

# Symbols show on the edited line only: the first line changes with the cursor.
key ctrl+End
shot last-line
key ctrl+Home
shot first-line
[ "$(changed last-line first-line 300x26+386+145)" -gt 100 ] ||
  fail "the marks of the title did not appear"
[ "$(changed last-line first-line 300x26+386+229)" -gt 100 ] ||
  fail "the marks of the last line did not disappear"
[ "$(changed last-line first-line 300x26+386+175)" -eq 0 ] ||
  fail "a line without the cursor changed"

command "Toggle Live Preview"
shot source
key ctrl+End
shot source-end
# The caret itself is a few pixels wide.
[ "$(changed source source-end 300x26+396+145)" -lt 100 ] ||
  fail "plain source changes with the cursor"
eventually grep -qx 'live_preview=off' "$notes/.mandua/settings"
command "Toggle Live Preview"
command "Toggle Formatting Bar"
eventually grep -qx 'format_bar=off' "$notes/.mandua/settings"
shot no-row
command "Toggle Formatting Bar"

command "Toggle Vim Mode"
key ctrl+End
text "o- a"
key Return
text "b"
key Escape
expect "Vim continues lists while inserting" \
  "# Trip" "- [ ] pack" "" "see **bold**" "- a" "- b"
key u
expect "Vim undoes the insertion at once" \
  "# Trip" "- [ ] pack" "" "see **bold**"
key Return
expect "Enter only moves in normal mode" "# Trip" "- [ ] pack" "" "see **bold**"
command "Checklist"
expect "commands are in the palette" "# Trip" "- [ ] pack" \
  "" "- [ ] see **bold**"
command "Toggle Light Theme"
shot light

# Without a pause, for longer than the five seconds that saving can wait.
command "Toggle Vim Mode"
xdotool type --delay 100 -- "$(printf 'never stopping %.0s' 1 2 3 4 5 6 7 8 9 10)" &
typing=$!
sleep 6.5
grep -q "never" "$notes"/*.md || fail "nothing is saved while typing goes on"
kill -0 "$typing" 2>/dev/null || fail "the typing ended too soon to tell"
wait "$typing"

key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
echo "gui format test: passed"
