#!/bin/sh
# Installs the program into a throwaway home directory with a space in its name,
# and uses it there without Docker, which only lends a screen and a server.
# Usage: program.sh
set -eu

stage=$PWD/.build/stage
work=$(mktemp -d "$PWD/.build/program test-XXXXXX")
shots=$PWD/.build/screenshots/program
dev=$(make -s print-image)
screen=mandua-program-test-$$
display=:$((100 + $$ % 800))
port=18794
real_path=$PATH
app=
server=
bus=

cleanup() {
  [ -z "$app" ] || kill "$app" 2>/dev/null || true
  [ -z "$server" ] || kill "$server" 2>/dev/null || true
  [ -z "$bus" ] || kill "$bus" 2>/dev/null || true
  PATH=$real_path
  docker rm -f "$screen" "$screen-server" >/dev/null 2>&1 || true
  docker images --format '{{.Repository}}:{{.Tag}}' | grep "^$screen-" |
    xargs -r docker rmi -f >/dev/null 2>&1 || true
  rm -rf -- "$work"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

fail() {
  echo "program test: $1" >&2
  [ ! -s "$work/log" ] || tail -n 20 "$work/log" | cut -c1-200 | sed 's/^/  /' >&2
  exit 1
}
says() {
  grep -q -- "$1" "$work/log" || fail "$2"
}

# Docker finds its configuration through the home directory, which changes here.
DOCKER_CONFIG=${DOCKER_CONFIG:-$HOME/.docker}
HOME="$work/a home"
# What is said is compared below.
unset LC_ALL LC_MESSAGES
LANG=C.UTF-8
export LANG
unset XDG_CONFIG_HOME MANDUA_HOST_NOTES MANDUA_HOST_HOME NOTES DISPLAY WAYLAND_DISPLAY
mkdir -p "$HOME/.local/bin" "$work/bin"
export HOME
prefix=$HOME/.local
# Neither Docker nor Claude Code are the real ones for the program.
printf '#!/bin/sh\nexit 1\n' >"$work/bin/docker"
cat >"$work/bin/claude" <<'END'
#!/bin/sh
file=$HOME/.claude.json
case "$1 $2" in
  "mcp get")
    [ -f "$file" ] || exit 1
    command=$(sed -n 's/.*"command":"\([^"]*\)".*/\1/p' "$file")
    arguments=$(sed -n 's/.*"args":\[\(.*\)\].*/\1/p' "$file" | tr -d '"' | tr , ' ')
    printf '  Command: %s\n  Args: %s\n' "$command" "$arguments"
    ;;
  "mcp add")
    shift 6
    command=$1
    shift
    list=
    for word in "$@"; do list="$list${list:+,}\"$word\""; done
    echo "{\"mcpServers\":{\"mandua\":{\"command\":\"$command\",\"args\":[$list]}}}" >"$file"
    ;;
  "mcp remove") rm "$file" ;;
esac
END
chmod 755 "$work/bin/docker" "$work/bin/claude"
PATH=$work/bin:$HOME/.local/bin:/usr/bin:/bin
# A bus of its own, so that nothing shows up on the desktop of who runs this.
dbus-daemon --session --nofork --print-address >"$work/bus" 2>/dev/null &
bus=$!
tries=50
until [ -s "$work/bus" ]; do
  tries=$((tries - 1))
  [ "$tries" -gt 0 ] || fail "no message bus"
  sleep 0.1
done
DBUS_SESSION_BUS_ADDRESS=$(cat "$work/bus")
export DBUS_SESSION_BUS_ADDRESS

install() {
  sh scripts/install.sh "$@" >"$work/log" 2>&1
}

echo mine >"$prefix/bin/mandua"
if install install "$stage" "$prefix"; then fail "replaced a program of the user"; fi
[ "$(cat "$prefix/bin/mandua")" = mine ] && [ ! -e "$prefix/lib/mandua" ] ||
  fail "changed something before checking"
rm "$prefix/bin/mandua"
install install "$stage" "$prefix" || fail "could not install"
says "mandua status" "did not say what to do next"
install install "$stage" "$prefix" || fail "could not update"

# A download installs itself, without being told what or where.
sh "$prefix/lib/mandua/install.sh" uninstall >"$work/log" 2>&1 || fail "could not remove itself"
[ ! -e "$prefix/lib/mandua" ] && [ ! -L "$prefix/bin/mandua" ] || fail "did not remove itself"
sh "$stage/install.sh" >"$work/log" 2>&1 || fail "the download could not install itself"
if sh "$prefix/lib/mandua/install.sh" >"$work/log" 2>&1; then fail "installed over itself"; fi
says "installed already" "did not say that it is installed"

# One folder for everything.
[ "$(mandua folder)" = "$HOME/mandua-notes" ] || fail "another folder by default"
mandua folder "$HOME/my notes" >"$work/log"
says "on this computer only" "did not say that it is not connected"
[ "$(mandua folder)" = "$HOME/my notes" ] || fail "did not remember the folder"
echo "# One" | mandua "$HOME/my notes" put one
mandua add Shelf >"$work/log"
says "^Added to Inbox$" "did not add a task without a date"
mandua add "Pay rent tomorrow 9pm" >"$work/log"
says "^Added to Inbox: Tomorrow, 21:00" "did not understand a date"
mkdir "$HOME/my notes/Tasks"
echo "- [ ] Paint the door" >"$HOME/my notes/Tasks/The house.md"
[ "$(mandua tasks | tr '\n' '|')" = "Inbox|  Shelf|  Pay rent  Tomorrow, 21:00|The house|  Paint the door|" ] ||
  fail "did not list the tasks"
[ "$(mandua tasks The house | wc -l)" = 2 ] || fail "did not list the tasks of a list"
if mandua tasks none >"$work/log" 2>&1; then fail "listed what is not there"; fi
says "There is no list with that name" "did not say that there is no such list"
if mandua status >"$work/log"; then fail "all fine without a server"; fi
mv "$HOME/my notes" "$HOME/away"
if mandua sync >"$work/missing" 2>&1; then fail "synchronized a folder that is missing"; fi
grep -q "Your notes folder is not here" "$work/missing" || fail "a missing folder is not told"
[ ! -e "$HOME/my notes" ] || fail "made an empty folder of notes"
mv "$HOME/away" "$HOME/my notes"
says "Fix: mandua connect$" "did not say how to connect"
if mandua sttus >"$work/log" 2>&1; then fail "accepted a mistyped command"; fi
says "neither a command nor a folder" "did not explain the mistake"

# All notes go to one file, and come back.
mandua copy "$work/all" >"$work/log" || fail "could not save a copy"
says "now also in" "did not tell where the copy is"
if mandua copy "$work/all" >"$work/log" 2>&1; then fail "it replaced a copy"; fi
mandua bring-back "$work/all.zip" >"$work/log" || fail "could not bring back a copy"
says "Everything in the copy was here already" "did not recognize its own notes"

# What is deleted waits in the trash.
echo "# Two" | mandua "$HOME/my notes" put "a folder/two"
mandua "$HOME/my notes" delete "a folder/two" >"$work/log"
mandua trash >"$work/log"
says "^a folder/two.md  " "did not list the trash"
mandua trash restore a folder/two >"$work/log" || fail "could not restore a note"
[ "$(mandua "$HOME/my notes" show "a folder/two")" = "# Two" ] || fail "did not restore the note"
if mandua trash restore none >"$work/log" 2>&1; then fail "restored what is not there"; fi
mandua "$HOME/my notes" delete "a folder/two" >"$work/log"
if echo n | mandua trash empty >"$work/log"; then fail "emptied the trash without a yes"; fi
says "Nothing was erased" "did not say that the trash stays"
mandua trash empty --yes >"$work/log" || fail "could not empty the trash"
mandua trash >"$work/log"
says "The trash is empty" "did not empty the trash"

# In the language of the system, unless the settings have another. What scripts
# read does not change.
if LC_ALL=es_PY.UTF-8 mandua status >"$work/log"; then fail "all fine without a server"; fi
says "Solución: mandua connect$" "did not speak Spanish"
# Asking for help, or a mistake, changes nothing.
mkdir "$work/nothing"
for name in folder copy bring-back add tasks trash today gui tui sync connect status remind pdf \
  mcp agent server; do
  (cd "$work/nothing" && mandua "$name" --help) >"$work/log" 2>&1 || fail "$name --help failed"
  says "mandua add <task>" "$name --help says something else"
done
for name in folder copy tasks; do
  ! (cd "$work/nothing" && mandua "$name" --hepl) >"$work/log" 2>&1 || fail "$name took --hepl"
done
for name in list restore; do
  ! mandua "$work/nothing/wrong" "$name" >"$work/log" 2>&1 || fail "$name read a wrong folder"
done
[ -z "$(ls -A "$work/nothing")" ] || fail "asking for help left something"
LC_ALL=es_PY.UTF-8 mandua help >"$work/log"
says "Abrir la aplicación de escritorio" "the help is not in Spanish"
if LC_ALL=es_PY.UTF-8 mandua "$HOME/my notes" show none 2>"$work/log"; then fail "no such note"; fi
says "Note not found: none" "scripts got another language"
mkdir -p "$HOME/my notes/.mandua"
echo "language=en" >"$HOME/my notes/.mandua/settings"
if LC_ALL=es_PY.UTF-8 mandua status >"$work/log"; then fail "all fine without a server"; fi
says "Fix: mandua connect$" "the setting did not win over the system"
rm "$HOME/my notes/.mandua/settings"

"$prefix/lib/mandua/mandua-server" "$work/server" --port $port >/dev/null 2>&1 &
server=$!
tries=50
until curl -sk -o /dev/null "https://127.0.0.1:$port"; do
  tries=$((tries - 1))
  [ "$tries" -gt 0 ] || fail "no server"
  sleep 0.1
done
# Each one connects a single device.
new_code() {
  MANDUA_CODE=$("$prefix/lib/mandua/mandua-server" "$work/server" code --address 127.0.0.1:$port)
  export MANDUA_CODE
}
new_code
MANDUA_PASSPHRASE="correct horse"
export MANDUA_PASSPHRASE
mandua connect >"$work/log" 2>&1 || fail "could not connect"
says "Connected. From now on ~/my notes" "did not say what was connected"
mandua sync >"$work/log" || fail "could not synchronize"
mandua status >"$work/log" || fail "something is wrong after connecting"
says "Up to date" "did not tell when it was synchronized"
says "Everything is fine" "did not say that all is fine"

# The secrets are not with the notes, which can be moved.
[ "$(ls "$HOME/.local/state/mandua/connections" | wc -l)" = 1 ] || fail "no secrets"
mv "$HOME/my notes" "$HOME/moved"
mandua "$HOME/moved" sync >"$work/log" || fail "not connected after moving the folder"
mv "$HOME/moved" "$HOME/my notes"

# A copy of the folder is a whole backup: on another computer it brings the
# preferences, but not the connection, and what is newer is not lost.
echo "zoom=2" >"$HOME/my notes/.mandua/settings"
cp -a "$HOME/my notes" "$work/backup"
echo "# Newer" | mandua "$HOME/my notes" put newer
echo "changed" >>"$HOME/my notes/one.md"
mandua sync >"$work/log" || fail "could not synchronize"
mkdir "$work/new home"
cp -a "$work/backup" "$work/new home/mandua-notes"
if HOME="$work/new home" mandua sync >"$work/log" 2>&1; then
  fail "the backup has the key to the server"
fi
says "mandua connect" "did not say how to connect a backup"
echo "# Restored" >"$work/new home/mandua-notes/restored.md"
new_code
HOME="$work/new home" mandua connect >"$work/log" 2>&1 || fail "backup not connected"
says "Sent 1, received 2, conflicts 0, pending 0" "restoring moved the wrong notes"
grep -q changed "$work/new home/mandua-notes/one.md" || fail "kept an old note"
grep -qx "zoom=2" "$work/new home/mandua-notes/.mandua/settings" || fail "no preferences"
mandua sync >"$work/log" || fail "could not synchronize"
[ -f "$HOME/my notes/newer.md" ] && [ -f "$HOME/my notes/restored.md" ] ||
  fail "restoring a backup lost notes"
[ -z "$(ls "$HOME/my notes/.trash")" ] || fail "restoring a backup deleted notes"
rm "$HOME/my notes/newer.md" "$HOME/my notes/restored.md"
mandua sync >"$work/log" || fail "could not synchronize"

# An agent of this computer.
mandua agent install --yes >"$work/log" 2>&1 </dev/null || fail "no agent"
says "has Mandu'a" "not added to Claude Code"
mandua status >"$work/log" || fail "the agent it installed is wrong"
says "uses ~/my notes, and can change notes" "does not know what the agent uses"
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}' \
  '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"create_note","arguments":{"name":"two"}}}' |
  mandua mcp >"$work/log"
says "synchronized with the user's server" "the agent does not know where it is"
[ -f "$HOME/my notes/two.md" ] || fail "the agent could not write"
new_code
mandua "$work/elsewhere" sync setup >/dev/null 2>&1
[ -f "$work/elsewhere/two.md" ] || fail "what the agent wrote did not arrive"
mandua folder "$HOME/other" >/dev/null
mandua agent install --yes --dir "$HOME/my notes" --read-only >"$work/log" 2>&1 </dev/null
if mandua status >"$work/log"; then fail "did not notice an agent elsewhere"; fi
says "another folder" "did not explain that the agent is elsewhere"
mandua folder "$HOME/my notes" >/dev/null
mandua agent uninstall --yes >"$work/log" 2>&1 || fail "could not remove the agent"
[ ! -f "$HOME/.claude.json" ] || fail "still in Claude Code"

# Reminders with no app open go with the program, also if it is updated.
reminding=$HOME/.config/autostart/mandua-remind.desktop
reminds() {
  for each in /proc/[0-9]*; do
    [ "$(readlink "$each/exe" 2>/dev/null)" = "$prefix/lib/mandua/mandua-remind" ] || continue
    echo "${each#/proc/}"
  done
}
now_reminds() {
  tries=50
  until [ "$(reminds | wc -l)" = "$1" ]; do
    tries=$((tries - 1))
    [ "$tries" -gt 0 ] || fail "$2"
    sleep 0.1
  done
}
starting=$HOME/.config/autostart/mandua.desktop
mandua remind on >"$work/log" || fail "no reminders"
echo "Exec=\"$prefix/lib/mandua/mandua-gui\" \"--hidden\"" >"$starting"
[ -f "$reminding" ] || fail "reminders do not start with the session"
now_reminds 1 "the program that reminds does not run"
install install "$stage" "$prefix" || fail "could not update"
[ -f "$reminding" ] || fail "updating turned the reminders off"
now_reminds 1 "the new program that reminds does not run"
sh "$prefix/lib/mandua/install.sh" uninstall >"$work/log" 2>&1 || fail "could not remove itself"
[ ! -e "$reminding" ] || fail "removing left the reminders behind"
[ ! -e "$starting" ] || fail "removing left the app starting with the session"
now_reminds 0 "removing left a program running"
install install "$stage" "$prefix" || fail "could not install again"
[ ! -e "$reminding" ] || fail "reminders came back by themselves"

# Each program carrying its own copy of everything would take several times this.
size=$(cd "$prefix/lib/mandua" && cat mandua mandua-* lib/libmandua.so lib/libmandua_diagram.so | wc -c)
[ "$size" -lt 16400000 ] || fail "the programs take $size bytes"
size=$(du -sb "$prefix/lib/mandua" | cut -f1)
[ "$size" -lt 49000000 ] || fail "everything takes $size bytes"

# The apps. Docker lends the screen, but the program runs on this system.
if mandua gui >"$work/log" 2>&1; then fail "opened without a screen"; fi
says "graphical session" "did not explain the lack of a screen"
mkdir -p "$shots"
PATH=$real_path docker run -d --rm --init --name "$screen" -u "$(id -u):$(id -g)" \
  -v /tmp/.X11-unix:/tmp/.X11-unix -v "$shots:/shots" "$dev" \
  Xvfb "$display" -screen 0 1280x800x24 >/dev/null
tries=50
until [ -S "/tmp/.X11-unix/X${display#:}" ]; do
  tries=$((tries - 1))
  [ "$tries" -gt 0 ] || fail "no screen"
  sleep 0.1
done
DISPLAY=$display "$prefix/lib/mandua/mandua-gui" >"$work/log" 2>&1 &
app=$!
# Closing it before it has started would only end it.
tries=200
until PATH=$real_path docker exec -e DISPLAY="$display" "$screen" \
  xdotool search --onlyvisible --class mandua-gui >/dev/null 2>&1; do
  kill -0 "$app" 2>/dev/null || fail "the desktop app does not run"
  tries=$((tries - 1))
  [ "$tries" -gt 0 ] || fail "the desktop app shows no window"
  sleep 0.1
done
sleep 2
PATH=$real_path docker exec "$screen" import -display "$display" -window root /shots/desktop.png ||
  fail "no picture"
kill "$app"
wait "$app" || fail "the desktop app did not close"
app=
# Diagrams need a library and fonts that are installed with the program.
mkdir -p "$work/drawings/.mandua"
printf 'd\nd\n' >"$work/drawings/.mandua/session"
printf '```mermaid\nflowchart LR\n  A[First] --> B[Second]\n```\n' >"$work/drawings/d.md"
DISPLAY=$display "$prefix/lib/mandua/mandua-gui" "$work/drawings" >"$work/log" 2>&1 &
app=$!
sleep 3
for keys in "mousemove 700 400 click 1" "key alt+p" "mousemove 700 600"; do
  # shellcheck disable=SC2086
  PATH=$real_path docker exec -e DISPLAY="$display" "$screen" xdotool $keys
  sleep 1
done
PATH=$real_path docker exec "$screen" import -display "$display" -window root /shots/diagram.png ||
  fail "no picture"
kill "$app"
wait "$app" || fail "the desktop app did not close"
app=
(sleep 1; printf p; sleep 1) |
  timeout 5 script -qec "'$prefix/lib/mandua/mandua-tui' '$work/drawings'" /dev/null >"$work/log" 2>&1 || true
says "┌" "the terminal app does not draw diagrams"
says "Second" "the terminal app does not draw diagrams"
# Runs the terminal app for a moment, or for longer on a busy computer, until it
# shows a text.
shown() {
  for limit in 3 8 20; do
    timeout "$limit" script -qec "$1" /dev/null </dev/null >"$work/log" 2>&1 || true
    if grep -q "$2" "$work/log"; then return; fi
  done
}
shown "mandua" "two"
says "two" "the terminal app does not show the usual folder"
# It opens on Home, which has the last note of that folder, maybe after its colour.
shown "mandua tui '$work/drawings'" "Continue: [^ ]*d"
says "Continue: [^ ]*d" "mandua tui does not open another folder"

# Other computers: the installed program makes the images it sends by itself.
SERVER_NAME=$screen-server
SERVER_IMAGE=$SERVER_NAME:latest
AGENT_IMAGE=$screen-agent:latest
export SERVER_NAME SERVER_IMAGE AGENT_IMAGE DOCKER_CONFIG
mkdir "$work/far"
cat >"$work/bin/ssh" <<'END'
#!/bin/sh
for line in "$@"; do
  if [ "$line" = exit ]; then exit 0; fi
done
cd "$FAR" && HOME=$FAR exec sh -c "$line"
END
chmod 755 "$work/bin/ssh"
rm "$work/bin/docker"
FAR=$work/far
export FAR
PATH=$PATH:$real_path
mandua server install me@far --address 127.0.0.1 --port 18795 >"$work/log" 2>&1 </dev/null ||
  fail "could not install a server"
says "For another device: mandua server code me@far" "did not name the command"
[ -f "$FAR/mandua-server/server.sqlite" ] || fail "the server is not there"
code=$(mandua server code me@far)
if printf '%s\n' "$code" "correct horse" "correct horse" |
  mandua agent install me@far >"$work/log" 2>&1; then
  fail "did not ask before putting notes beside the server"
fi
says "accept with --yes" "did not say how to accept"
printf '%s\n' "$code" "correct horse" "correct horse" |
  mandua agent install me@far --yes >"$work/log" 2>&1 || fail "no agent on the other"
says "Installed on me@far, with the notes in $FAR/mandua-notes" "agent elsewhere"
mandua agent uninstall me@far --yes >"$work/log" 2>&1 || fail "agent not removed"
mandua server uninstall me@far >"$work/log" 2>&1 || fail "server not removed"

install uninstall "$prefix" || fail "could not uninstall"
[ -z "$(find "$prefix" ! -type d ! -path "$prefix/state/mandua/*")" ] ||
  fail "left files behind"
[ -n "$(ls "$prefix/state/mandua/connections")" ] || fail "forgot the connection"
[ -f "$HOME/my notes/one.md" ] && [ -f "$HOME/.config/mandua/config" ] ||
  fail "removed notes or preferences"

echo "program test passed"
