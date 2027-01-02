#!/bin/sh
# Creates and removes folders, asks a pretend desktop to show files, opens the
# About dialog and watches the connection status under a virtual X server.
# Usage: xvfb-run gui_folders.sh <mandua-gui> <screenshot-directory> <mandua>
#        <mandua-server> <part>
# The parts are independent: files, move, group and sort.
set -eu

app=$1
shots=$2
cli=$3
server=$4
part=$5
notes=$(mktemp -d)
work=$(mktemp -d)
pids=
pid=
served=
cleanup() {
  for each in $pid $pids $served; do kill "$each" 2>/dev/null || true; done
  rm -rf -- "$notes" "$work"
}
trap cleanup EXIT

# What the app opens in a browser.
mkdir -p "$work/bin"
printf '#!/bin/sh\necho "$1" >>"%s"\n' "$work/browsed" >"$work/bin/xdg-open"
chmod +x "$work/bin/xdg-open"
export PATH="$work/bin:$PATH"

fail() {
  echo "gui folders test: $1" >&2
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

text() {
  xdotool type --delay 40 -- "$1"
  sleep 0.3
}

click() {
  xdotool mousemove "$2" "$3"
  sleep 0.1
  xdotool click "$1"
  sleep 0.5
}

shot() {
  sleep 0.3
  import -window root "$shots/$1.png"
}

command() {
  key ctrl+shift+p
  text "$1"
  key Return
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
  window=$(xdotool search --onlyvisible --class mandua-gui | head -n 1)
  xdotool windowactivate --sync "$window"
  resize 1280 760
  sleep 1
}

quit() {
  key ctrl+q
  wait "$pid" || fail "application exited with an error"
  pid=
}

# Checks the last call the file manager got.
asked() {
  eventually grep -q "member=$1" "$work/calls"
  eventually grep -qF "string \"$2\"" "$work/calls"
  : >"$work/calls"
}

absent() {
  [ ! -e "$1" ]
}

mkdir -p "$shots" "$notes/work" "$notes/.mandua"
printf 'plan\n' >"$notes/work/The plan.md"
printf 'work/The plan\nwork/The plan\n' >"$notes/.mandua/session"
. "$(dirname "$0")/window_manager.sh"
pids=$wm

files() {

# A session bus without a file manager: calls are recorded, then fail.
dbus-daemon --session --nofork --address="unix:path=$work/bus" &
pids="$pids $!"
eventually test -S "$work/bus"
dbus-monitor --address "unix:path=$work/bus" \
  "interface='org.freedesktop.FileManager1'" >>"$work/calls" &
pids="$pids $!"
export MANDUA_SESSION_BUS="unix:path=$work/bus"
export MANDUA_HOST_NOTES="/home/some one/notes"

start
# The button beside the search.
click 1 219 74
text "ideas/later"
shot new-folder
key Return
eventually test -d "$notes/ideas/later"
shot created
# Rows: ideas, later, work, The plan. The menu of "later".
click 3 100 140
shot folder-menu
key Down Down Return
text "deep"
key Return
eventually test -d "$notes/ideas/later/deep"
click 3 100 168
key Up Return
eventually absent "$notes/ideas/later/deep"
click 1 100 140
key Delete
eventually absent "$notes/ideas/later"
# "work" is not empty.
click 1 100 140
key Delete
shot confirm
key Escape
[ -f "$notes/work/The plan.md" ] || fail "a folder with notes was removed"
click 1 100 140

key alt+shift+r
asked ShowItems "file:///home/some%20one/notes/work/The%20plan.md"
shot no-file-manager
click 3 100 140
key Up Up Up Return
asked ShowFolders "file:///home/some%20one/notes/work"
command "Copy Note Path"
[ "$(xclip -selection clipboard -o)" = \
  "/home/some one/notes/work/The plan.md" ] || fail "wrong path was copied"

command "About"
shot about
key shift+Tab Return
xclip -selection clipboard -o >"$work/about"
for name in Version Commit Compiler wxWidgets GTK sqlite3 libsodium md4c; do
  grep -Eq "^$name: .+" "$work/about" || fail "About does not tell $name"
done
# The line with the heart opens the page of the project, also with the keyboard.
key shift+Tab Return
eventually grep -qx https://github.com/apojomovsky/mandua "$work/browsed"
key Escape

# An address in a note opens with Ctrl and a click, or with the key of links.
# Only those of the web do.
click 1 500 400
key ctrl+a
text "https://example.org/click"
xdotool mousemove 420 160 keydown ctrl
sleep 0.3
shot address
xdotool click 1 keyup ctrl
eventually grep -qx https://example.org/click "$work/browsed"
key ctrl+a
text "[a page](https://example.org/key)"
key Left Left F12
eventually grep -qx https://example.org/key "$work/browsed"
key ctrl+a
text "[a file](file:///etc/hosts)"
key Left Left F12
sleep 0.5
if grep -q hosts "$work/browsed"; then fail "a file was opened"; fi
[ "$(xclip -selection clipboard -o)" = file:///etc/hosts ] ||
  fail "the other link was not copied"
quit

# Without a proxy or a container, paths are those of the notes.
unset MANDUA_HOST_NOTES
start
key alt+shift+r
asked ShowItems "file://$notes/work/The%20plan.md"
shot not-a-client
key ctrl+w
shot empty
quit

# Folders stay folded after creating a note, and after starting again.
mkdir -p "$notes/a"
printf 'x\n' >"$notes/a/x.md"
printf 'y\n' >"$notes/work/y.md"
start
click 1 100 112
eventually grep -qx a "$notes/.mandua/folded"
key ctrl+n
text "work/new"
key Return
eventually test -f "$notes/work/new.md"
[ "$(cat "$notes/.mandua/folded")" = a ] || fail "creating a note unfolded others"
quit
start
shot folded
# Rows: a, ideas, work, new, The plan, y.
click 1 100 256
command "Copy Note Path"
[ "$(xclip -selection clipboard -o)" = "$notes/work/y.md" ] ||
  fail "folders did not stay folded"
command "Collapse All Folders"
eventually grep -qx work "$notes/.mandua/folded"
shot all-folded
quit
rm -r "$notes/a" "$notes/work/y.md" "$notes/work/new.md" "$notes/.mandua/folded"

# The connection status follows the server.
export MANDUA_TOKEN=folders-test-token-0123456789
export MANDUA_PASSPHRASE="correct horse battery"
serve() {
  "$server" "$work/${1:-server}" --port 18790 --http >"$work/server.log" 2>&1 &
  served=$!
  eventually curl -s -o /dev/null http://127.0.0.1:18790
}
serve
"$cli" "$notes" sync setup http://127.0.0.1:18790 >/dev/null
start
sleep 1
shot connected
kill "$served"
wait "$served" || true
command "Sync Now"
sleep 1
shot offline
# One that does not know this device.
serve other-server
command "Sync Now"
sleep 1
shot error
# Synchronizing leads to connecting again once it was refused.
command "Sync Now"
eventually xdotool search --onlyvisible --name "^Devices$"
key Escape
quit
kill "$served"
wait "$served" || true
serve
start
sleep 1
shot connected-again
for other in offline error; do
  # The foot of the sidebar.
  changed=$(compare -metric AE -extract 230x24+10+745 "$shots/connected.png" \
    "$shots/$other.png" null: 2>&1 | cut -d' ' -f1 || true)
  [ "$changed" -gt 20 ] || fail "the status looks connected when $other"
done
quit
kill "$served"
}

# Presses at a point and moves in steps, as a hand would, to another.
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

release() {
  xdotool mouseup 1
  sleep 0.5
}

drag() {
  press "$@"
  release
}

move() {
  mkdir "$notes/archive"
  printf 'old\n' >"$notes/archive/Old.md"
  printf 'see [[work/The plan]]\n' >"$notes/Home.md"
  start
  # Rows: archive, Old, work, The plan, Home.
  key ctrl+End
  text "unsaved "
  press 100 168 100 112
  shot drag-folder
  xdotool keydown Escape
  sleep 0.06
  xdotool keyup Escape
  sleep 0.2
  shot drag-cancelled
  release
  [ -d "$notes/work" ] || fail "a cancelled drag moved the folder"
  drag 100 168 100 112
  eventually test -f "$notes/archive/work/The plan.md"
  absent "$notes/work" || fail "the folder was copied"
  # The open note followed, with its edit.
  key ctrl+Home
  click 1 700 400
  key ctrl+End
  text "typed"
  key ctrl+s
  grep -q 'unsaved typed' "$notes/archive/work/The plan.md" ||
    fail "the open note did not follow its folder"
  absent "$notes/work" || fail "saving brought the old folder back"
  shot moved

  # Rows: archive, work, The plan, Old, Home. Below them is the top level.
  press 100 168 100 500
  shot drag-top
  release
  eventually test -f "$notes/The plan.md"
  eventually grep -qF 'see [[The plan]]' "$notes/Home.md"
  # Rows: archive, work, Old, Home, The plan. Notes go into folders too,
  # and one dropped on a note joins its folder.
  drag 100 196 100 140
  eventually test -f "$notes/archive/work/Home.md"
  # Rows: archive, work, Home, Old, The plan. Without effect: into itself.
  drag 100 112 100 140
  [ -d "$notes/archive/work" ] || fail "a folder went inside itself"

  # F2 renames the selected folder.
  click 1 100 140
  click 1 100 140
  key F2
  # Only the name is selected, not the folder before it.
  key ctrl+a
  text "projects/2027"
  key Return
  eventually test -f "$notes/projects/2027/Home.md"
  # Rows: archive, Old, projects, 2027, Home, The plan.
  click 3 100 168
  shot menu
  key Up Return
  shot trash
  key alt+m
  eventually sh -c "ls '$notes'/.trash/*/files/projects/2027/Home.md"
  eventually absent "$notes/projects"
  quit
  grep -qx 'The plan' "$notes/.mandua/session" || fail "the tab was lost"
}

together() {
  for name in X1 X2 X3; do eventually test -f "$notes/$1/$name.md"; done
  eventually grep -qxF "[[$1/X1]] [[$1/X2]] [[$1/X3]]" "$notes/work/The plan.md"
}

group() {
  mkdir "$notes/zz"
  i=10
  while [ $i -lt 50 ]; do
    mkdir "$notes/f$i"
    i=$((i + 1))
  done
  for name in X1 X2 X3; do printf '%s\n' "$name" >"$notes/zz/$name.md"; done
  printf '[[zz/X1]] [[zz/X2]] [[zz/X3]]\n' >"$notes/work/The plan.md"
  start
  # The last three rows, far below the first folder.
  click 1 100 284
  key End
  key shift+Up shift+Up
  shot several
  command "Move to Folder"
  text "f10"
  shot move-to
  key Return
  together f10
  shot moved-together
  # Undo, in the status bar.
  click 1 597 754
  together zz
  # Dragged to the top edge, the list goes on until its first folder.
  click 1 100 284
  key End
  key shift+Up shift+Up
  press 100 730 100 112
  sleep 7
  shot drag-together
  release
  together f10
  click 1 597 754
  together zz
  # The list keeps the keyboard, with the next one.
  click 1 100 284
  key End
  key Delete
  eventually absent "$notes/zz/X3.md"
  key Delete
  eventually absent "$notes/zz/X2.md"
  shot deleted
  [ -f "$notes/zz/X1.md" ] || fail "more than two were deleted"
  quit
}

dated() {
  printf 'text\n' >"$notes/$1.md"
  touch -d "$2 days ago" "$notes/$1.md"
}

sort_notes() {
  mkdir "$notes/zoo"
  dated "Chapter 10" 2
  dated "Chapter 2" 9
  dated "Chapter 1" 400
  dated "zoo/Old" 30
  start
  # Rows: work, The plan, zoo, Old, Chapter 1, Chapter 2, Chapter 10.
  click 1 100 284
  shot sort-name
  # o in the list, and the third of the four.
  key o
  shot sort-menu
  key Down Down Down Return
  eventually grep -qx 'sort=newest' "$notes/.mandua/settings"
  xdotool mousemove 900 600
  shot sort-newest
  # Rows: work, The plan, zoo, Old, Chapter 10, Chapter 2, Chapter 1. Writing in the last one
  # takes it to the top, but not while the pointer is in the list.
  click 1 100 284
  key Return
  text "new "
  key ctrl+s
  shot sort-waits
  xdotool mousemove 900 600
  sleep 0.5
  shot sort-settled
  # It is the first of the notes now, so clicking the last opens another.
  click 1 100 284
  key Return
  text "more "
  key ctrl+s
  eventually grep -q '^new ' "$notes/Chapter 1.md"
  eventually grep -q '^more ' "$notes/Chapter 2.md"
  quit
  start
  shot sort-again
  quit
  # Looking at one note after another, in the same tab: the newest folder is the first, with a
  # note that is empty and one that is not.
  mkdir "$notes/new"
  : >"$notes/new/Empty.md"
  printf '# Full\n\nWith [[Nobody]] and **more**.\n' >"$notes/new/Full.md"
  start
  for _ in 1 2 3 4; do
    click 1 100 140
    click 1 100 169
  done
  shot looked
  kill -0 "$pid" || fail "looking at notes closed the app"
  quit
  grep -qx 'sort=newest' "$notes/.mandua/settings" || fail "the order was lost"
}

case $part in
  sort) sort_notes ;;
  files | move | group) "$part" ;;
  *) fail "unknown part $part" ;;
esac
echo "gui folders test: $part passed"
