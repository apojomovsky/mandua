#!/bin/sh
# Drives the real application under a virtual X server and checks the files.
# Usage: xvfb-run gui_smoke.sh <mandua-gui> <screenshot-directory> <mandua>
#        <mandua-server>
set -eu

app=$1
shots=$2
cli=$3
server=$4
notes=$(mktemp -d)
work=$(mktemp -d)
pid=
wm=
served=
fresh=
cleanup() {
  [ -z "$fresh" ] || kill "$fresh" 2>/dev/null || true
  [ -z "$pid" ] || kill -9 "$pid" 2>/dev/null || true
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  [ -z "$served" ] || kill "$served" 2>/dev/null || true
  rm -rf -- "$notes" "$work"
}
trap cleanup EXIT

fail() {
  echo "gui smoke test: $1" >&2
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

start() {
  "$app" "$notes" &
  pid=$!
  eventually xdotool search --onlyvisible --class mandua-gui
  sleep 1
}

mkdir -p "$notes/projects" "$notes/journal" "$shots"
cat >"$notes/projects/Road map.md" <<'EOF'
# Road map

A **second brain** that stays *fast* and keeps plain Markdown files.

## This week

- Real folders and ordinary filenames
- A desktop interface that looks good
- Quick open with `Ctrl+P`

> Notes are yours: open them with any editor.

See [the specification](specs/0001-product.md).

```
make gui NOTES=~/notes
```
EOF
printf '# Ideas\n' >"$notes/Ideas.md"
printf '# Groceries\n\n- yerba\n- mandió\n' >"$notes/Groceries.md"
printf '# Yesterday\n' >"$notes/journal/2026-12-21.md"
printf 'title\r\n\ttabbed\r\n' >"$notes/windows.md"

openbox >/dev/null 2>&1 &
wm=$!

start
shot 01-start

key ctrl+n
text "journal/Today"
shot 02-new-note
key Return
text "Che ra'y, mandu'a: ñandutí"
sleep 1.5
grep -q "ñandutí" "$notes/journal/Today.md" || fail "autosave did not write"
grep -q "^# Today$" "$notes/journal/Today.md" || fail "heading missing"

key ctrl+p
text "road"
shot 03-quick-open
key Return
sleep 0.5
shot 04-editor

key ctrl+p
text "windows"
key Return
text "x"
key ctrl+s
printf 'xtitle\r\n\ttabbed\r\n' | cmp - "$notes/windows.md" ||
  fail "bytes were not preserved"

printf 'changed elsewhere\n' >"$notes/windows.md"
text "y"
key ctrl+s
grep -q "changed elsewhere" "$notes/windows.md" || fail "external edit lost"
grep -q "^xytitle" "$notes/windows-conflict.md" || fail "no conflict copy"
shot 05-conflict

key ctrl+shift+f
text "yerba"
shot 06-search
key Return
key ctrl+End
text "cocido"
key ctrl+s
grep -q "cocido" "$notes/Groceries.md" || fail "Enter did not open the result"
key ctrl+shift+f
key Escape

key ctrl+p
text "Ideas"
key Return
key ctrl+shift+d
shot 07-confirm
key alt+y
eventually test -f "$notes/.trash/Ideas.md"
[ ! -e "$notes/Ideas.md" ] || fail "note was not moved"

# Edits still unsaved when the window is closed must reach the disk.
key ctrl+p
text "Groceries"
key Return
key ctrl+End
xdotool type "chipa"
key ctrl+q
# The outer timeout bounds this wait if the window refuses to close.
wait "$pid" || fail "application exited with an error"
pid=
grep -q "chipa" "$notes/Groceries.md" || fail "quit did not save"

# Vim mode: enabled from settings, applied to the real file and remembered.
printf 'uno dos\ntres\n' >"$notes/vim.md"
start
key ctrl+comma
shot 08-settings
key space
key Escape
key ctrl+p
text "vim"
key Return
text "dw"
text "iche "
key Escape
text "j"
text "dd"
text "u"
shot 09-vim
key ctrl+s
printf 'che dos\ntres\n' | cmp - "$notes/vim.md" || fail "Vim editing failed"
text "viwy"
# xdotool remaps a key for each accented letter; faster typing loses some.
xdotool type --delay 120 "oñandutí"
sleep 0.4
key Escape
key ctrl+s
grep -q "^ñandutí$" "$notes/vim.md" || fail "Vim open line failed"
text "u"
# Searching, the clipboard, replacing, saving and closing.
text "gg/tr"
shot 09-vim-search
key Return
text '"+yy'
[ "$(timeout 5 xclip -selection clipboard -o)" = "tres" ] ||
  fail "Vim did not reach the clipboard"
text ":%s/e/3/g"
key Return
shot 09-vim-replace
text ":w"
key Return
sleep 0.4
printf 'ch3 dos\ntr3s\n' | cmp - "$notes/vim.md" || fail "Vim replace failed"
key ctrl+u
text "ux."
text "uu:q"
key Return
sleep 0.4
shot 09-vim-closed
printf 'che dos\ntres\n' | cmp - "$notes/vim.md" || fail "Vim close did not save"
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
printf 'che dos\ntres\n' | cmp - "$notes/vim.md" || fail "insert did not undo"
grep -q "^vim=on$" "$notes/.mandua/settings" || fail "setting not saved"

# Workbench: tabs, splits, renaming, zoom, themes and session restore.
setting() {
  grep -q "^$1$" "$notes/.mandua/settings"
}
open() {
  key ctrl+p
  text "$1"
  key Return
}
sed -i 's/^vim=on$/vim=off/' "$notes/.mandua/settings"
rm -f "$notes/.mandua/session"
printf 'alpha\n' >"$notes/alpha.md"
printf 'beta\n' >"$notes/beta.md"
printf 'gamma\n' >"$notes/gamma.md"
start
open alpha
open beta
open gamma
shot 10-tabs
key alt+3
key ctrl+End
text "two"
key ctrl+Tab
key ctrl+End
text "three"
key ctrl+w
grep -q "three" "$notes/gamma.md" || fail "closing a tab did not save it"
key ctrl+shift+t
key ctrl+End
text "again"
key ctrl+s
grep -q "threeagain" "$notes/gamma.md" || fail "closed tab did not reopen"

key F2
text "archive/delta"
key Return
eventually test -f "$notes/archive/delta.md"
[ ! -e "$notes/gamma.md" ] || fail "rename left the old file"

key ctrl+shift+p
text "split right"
shot 11-commands
key Return
shot 12-split

key ctrl+f
text "alp"
key Escape

key ctrl+equal
key ctrl+equal
eventually setting zoom=2
shot 13-zoom
key ctrl+minus
eventually setting zoom=1
key ctrl+0
eventually setting zoom=0
# Scrolling zooms everything, over the text and over the sidebar alike.
for x in 600 100; do
  xdotool mousemove "$x" 400 keydown ctrl click 4 click 4 keyup ctrl
  eventually setting zoom=2
  xdotool keydown ctrl click 5 click 5 keyup ctrl
  eventually setting zoom=0
done

key ctrl+shift+p
text "light"
key Return
eventually setting light=on
shot 14-light
key ctrl+comma
shot 15-settings-light
key Escape

xdotool mousemove 600 400 click 3
sleep 0.5
shot 16-context-menu
key Escape

# The first row is the "archive" folder; its menu creates a note inside it.
xdotool mousemove 56 147 click 3
sleep 0.5
key Down Return
text "epsilon"
key Return
eventually test -f "$notes/archive/epsilon.md"
key ctrl+w

key ctrl+b
eventually setting sidebar=off
key ctrl+b
eventually setting sidebar=on

key ctrl+k ctrl+w
shot 17-empty
key ctrl+shift+t
key ctrl+shift+t
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
[ "$(sort -u "$notes/.mandua/session" | wc -l)" -eq 2 ] ||
  fail "open tabs were not remembered"

# Preview: formatted text that never changes the note.
rm -f "$notes/.mandua/session"
sed -i 's/^light=on$/light=off/' "$notes/.mandua/settings"
mkdir "$notes/assets"
convert -size 160x60 gradient:'#4c8dff-#9d6cff' "$notes/assets/banner.png"
cat >"$notes/preview.md" <<'EOF'
[Road map](<projects/Road map.md>)

# Heading one

Plain, **bold**, *italic*, ~~struck~~, `inline code` and ñandutí.

## Lists

- first
- second
    1. nested
    2. numbers

- [x] done task
- [ ] open task

> A quoted thought,
> on two lines.

| Name | Amount |
|------|--------|
| yerba | 2 |
| chipa | 12 |

```cpp
int main() {
  return 0;  // indented
}
```

---

![banner](assets/banner.png)

<b>raw HTML stays text</b>
EOF
cp "$notes/preview.md" "$work/preview.orig"
start
open preview
key ctrl+shift+v
shot 18-preview
text "typed while reading"
key ctrl+s
cmp "$notes/preview.md" "$work/preview.orig" || fail "preview changed the note"
key Next
key Next
shot 19-preview-end
key Prior
key Prior

key ctrl+shift+v
key ctrl+End
text "back in the source"
key ctrl+s
grep -q "back in the source" "$notes/preview.md" || fail "source not restored"

key ctrl+k v
text " and beside it"
sleep 0.5
shot 20-side-by-side
key ctrl+s
grep -q "source and beside it" "$notes/preview.md" || fail "split lost focus"

# The first line of the preview is a link to another note.
key ctrl+k v
key ctrl+shift+v
xdotool mousemove 390 133 click 1
sleep 1
shot 21-followed-link
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
grep -q "Road map" "$notes/.mandua/session" || fail "link was not followed"

# Attachments: pasted pictures and files become files of the notes.
clipboard() {
  xclip -selection clipboard "$@" >/dev/null 2>&1
}
rm -f "$notes/.mandua/session"
printf '# Pictures\n\n' >"$notes/pictures.md"
printf 'manual\n' >"$work/user manual.txt"
start
open pictures
key ctrl+End
clipboard -t image/png -i "$notes/assets/banner.png"
key ctrl+v
key ctrl+s
grep -Eq '^!\[image-[0-9-]+\]\(assets/image-[0-9-]+\.png\)$' \
  "$notes/pictures.md" || fail "picture was not pasted"
set -- "$notes"/assets/image-*.png
[ -f "$1" ] || fail "picture was not stored"
key Return
printf 'file://%s\r\n' "$work/user%20manual.txt" >"$work/uris"
clipboard -t text/uri-list -i "$work/uris"
key ctrl+v
key ctrl+s
grep -q '\[user-manual.txt\](assets/user-manual.txt)$' "$notes/pictures.md" ||
  fail "copied file was not attached"
cmp "$notes/assets/user-manual.txt" "$work/user manual.txt" ||
  fail "attached file differs"
key Return
printf 'just text' >"$work/text"
clipboard -i "$work/text"
key ctrl+v
key ctrl+s
grep -q '^just text$' "$notes/pictures.md" || fail "text was not pasted"
key ctrl+shift+v
shot 27-attachments
key ctrl+shift+v
printf 'picked\n' >"$work/picked.csv"
key ctrl+End Return
key ctrl+shift+p
text "Insert File"
key Return
sleep 1
text "$work/picked.csv"
shot 28-insert-file
key Return
sleep 1
key ctrl+s
grep -q '\[picked.csv\](assets/picked.csv)' "$notes/pictures.md" ||
  fail "chosen file was not attached"
key F2
text "archive/pictures"
key Return
eventually grep -q '](\.\./assets/user-manual.txt)' "$notes/archive/pictures.md"
key ctrl+End
text " moved"
key ctrl+s
grep -q 'picked.csv) moved$' "$notes/archive/pictures.md" ||
  fail "moved note was not saved"
[ ! -e "$notes/archive/pictures-conflict.md" ] || fail "move caused a conflict"
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=

# Wiki links: completion, following, backlinks and renaming.
mkdir -p "$notes/wiki"
printf '# Zebra\n' >"$notes/wiki/Zebra.md"
printf 'Stripes are described in [[Zebra|the zebra note]].\n' \
  >"$notes/wiki/Source.md"
printf 'links\n' >"$notes/links.md"
start
open links
key ctrl+End
text "see [[Zeb"
shot 29-link-completion
key Return
key ctrl+s
grep -q 'see \[\[Zebra\]\]' "$notes/links.md" || fail "link was not completed"
key Left Left Left
key F12
key ctrl+End
text "followed"
key ctrl+s
grep -q '^followed' "$notes/wiki/Zebra.md" || fail "link was not followed"
key ctrl+shift+b
sleep 0.5
shot 30-backlinks
setting backlinks=on || fail "backlinks panel was not remembered"
key F2
text "wiki/Quagga"
key Return
eventually grep -q 'see \[\[Quagga\]\]' "$notes/links.md"
grep -q '\[\[Quagga|the zebra note\]\]' "$notes/wiki/Source.md" ||
  fail "renaming did not update links"
key ctrl+shift+b
open links
key ctrl+End
key Return
# No existing name matches, so the list closes while typing.
text "[[Brand New]]"
key Left Left Left
key F12
eventually test -f "$notes/Brand New.md"
printf '[[Source]] is where the story starts.\n' >"$notes/wiki/Jump.md"
open links
open Jump
shot 31-wiki-link
key ctrl+shift+v
shot 32-wiki-preview
xdotool mousemove 390 133 click 1
sleep 1
key ctrl+shift+v
key ctrl+End
text "clicked"
key ctrl+s
grep -q '^clicked' "$notes/wiki/Source.md" ||
  fail "wiki link in the preview was not followed"
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=

# Automatic sync: edits reach another device, and theirs appear here.
export MANDUA_TOKEN=smoke-test-token-0123456789
export MANDUA_PASSPHRASE="correct horse battery"
"$server" "$work/server" --port 18788 --http >"$work/server.log" &
served=$!
eventually curl -s -o /dev/null http://127.0.0.1:18788
notes=$work/a
other=$work/b
mkdir "$notes" "$other"
printf '# Shared\n' >"$notes/shared.md"
"$cli" "$notes" sync setup http://127.0.0.1:18788 >/dev/null
"$cli" "$other" sync setup http://127.0.0.1:18788 >/dev/null

# Waits until the other device receives a line containing the given text.
received() {
  tries=30
  until "$cli" "$other" sync >/dev/null &&
    "$cli" "$other" show shared | grep -q "$1"; do
    tries=$((tries - 1))
    [ "$tries" -gt 0 ] || fail "not synchronized: $1"
    sleep 0.5
  done
}

start
key ctrl+End
text "from the desktop"
received "from the desktop"

printf '# Shared\nfrom elsewhere\n' | "$cli" "$other" put shared
"$cli" "$other" sync >/dev/null
key ctrl+shift+p
text "sync now"
key Return
eventually grep -q "from elsewhere" "$notes/shared.md"
sleep 1
shot 22-synced
# Typing into the reloaded tab must build on what arrived.
key ctrl+End
text "and back"
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
received "and back"
received "from elsewhere"
[ ! -e "$notes/shared-conflict.md" ] || fail "reload caused a conflict"

# Setup in the app: join the vault above, after a wrong passphrase.
connect() {
  text "$1"
  key Tab
  text "$MANDUA_TOKEN"
  key Return
  sleep 1
}
notes=$work/c
mkdir "$notes"
start
key ctrl+shift+p
text "sync now"
key Return
shot 23-sync-setup
connect http://127.0.0.1:18788
text "not the passphrase"
key Return
sleep 3
shot 24-sync-refused
[ ! -e "$notes/.mandua/sync.sqlite" ] || fail "wrong passphrase was accepted"
key ctrl+a
text "$MANDUA_PASSPHRASE"
key Return
eventually grep -q "from elsewhere" "$notes/shared.md"
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=

# Setup in the app: create the vault of a new server.
env -u MANDUA_TOKEN "$server" "$work/fresh" --port 18789 >"$work/fresh.log" &
fresh=$!
eventually curl -sk -o /dev/null https://127.0.0.1:18789
notes=$work/d
mkdir "$notes"
printf '# First\n' >"$notes/first.md"
start
key ctrl+shift+p
text "set up sync"
key Return
MANDUA_CODE=$("$server" "$work/fresh" code --address 127.0.0.1:18789)
export MANDUA_CODE
text "$MANDUA_CODE"
key Return
sleep 1
text "$MANDUA_PASSPHRASE"
key Tab
text "$MANDUA_PASSPHRASE"
key Return
sleep 3
shot 25-recovery-key
key Escape
key space
key Return
sleep 1
shot 26-after-setup
key ctrl+q
wait "$pid" || fail "application exited with an error"
pid=
mkdir "$work/e"
"$cli" "$work/e" sync setup >/dev/null
"$cli" "$work/e" show first | grep -q "^# First$" ||
  fail "created vault did not receive the notes"

echo "gui smoke test passed"
