#!/bin/sh
# Exports a note from the desktop app under a virtual X server.
# Usage: xvfb-run gui_export.sh <mandua-gui> <screenshot-directory>
set -eu

app=$1
shots=$2
work=$(mktemp -d)
notes=$work/notes
export HOME="$work/home"
unset XDG_CONFIG_HOME XDG_STATE_HOME || true
pid=
wm=
cleanup() {
  [ -z "$pid" ] || kill -9 "$pid" 2>/dev/null || true
  [ -z "$wm" ] || kill "$wm" 2>/dev/null || true
  rm -rf -- "${work:?}"
}
trap cleanup EXIT

fail() {
  echo "gui export test: $1" >&2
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

key() {
  xdotool key --delay 60 "$@"
  sleep 0.4
}

text() {
  xdotool type --delay 30 "$1"
  sleep 0.4
}

shot() {
  sleep 0.3
  import -window root "$shots/$1.png"
}

export_note() {
  key ctrl+shift+p
  text "export to pdf"
  key Return
}

mkdir -p "$shots" "$notes/.mandua" "$HOME/Documents" "$work/shared"
printf 'Plan\nPlan\n' >"$notes/.mandua/session"
printf '# The plan\n\nFirst things first.\n\n```mermaid\nflowchart LR\n  A --> B\n```\n' >"$notes/Plan.md"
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

# To the usual place, with what is on the screen.
xdotool mousemove 700 400 click 1
key ctrl+End
text "Written just now."
export_note
shot where
key Return
eventually test -s "$HOME/Documents/Plan.pdf"
shot done
key Escape
pdftotext "$HOME/Documents/Plan.pdf" "$work/text"
grep -q "Written just now" "$work/text" || fail "the last edits are missing"
[ "$(pdffonts "$HOME/Documents/Plan.pdf" | grep -c Inter)" -gt 0 ] || fail "not with its fonts"

# Nothing is replaced without asking.
printf 'mine\n' >"$HOME/Documents/Plan.pdf"
export_note
shot replace
key Return
shot question
# It is in front and has the keyboard, and a click outside is a no.
[ "$(xdotool getwindowname "$(xdotool getwindowfocus)")" = "Export to PDF" ] ||
  fail "the question has no keyboard"
xdotool mousemove 1100 650 click 1
sleep 0.5
[ "$(xdotool search --onlyvisible --name '^Export to PDF$' | wc -l)" -eq 0 ] ||
  fail "a click outside does not close the question"
[ "$(cat "$HOME/Documents/Plan.pdf")" = mine ] || fail "it replaced a file"
# The keyboard goes through the two buttons only, in both directions.
export_note
key Return
key Tab Tab Return
[ "$(cat "$HOME/Documents/Plan.pdf")" = mine ] || fail "Tab does not go round the buttons"
export_note
key Return
key shift+Tab Return
eventually grep -aq '^%PDF-' "$HOME/Documents/Plan.pdf"
key Escape
printf 'mine\n' >"$HOME/Documents/Plan.pdf"
export_note
key Return
key alt+r
eventually grep -aq '^%PDF-' "$HOME/Documents/Plan.pdf"
key Escape

# To another place, which is offered the next time.
export_note
text "$work/shared"
key Return
eventually test -s "$work/shared/Plan.pdf"
key Escape
grep -q "^exports=$work/shared$" "$HOME/.config/mandua/config" || fail "the folder was not remembered"

# With the dialog of the system.
export_note
key Down Down Down Return
sleep 0.7
shot dialog
key ctrl+a
text "$work/shared/chosen.pdf"
key Return
sleep 0.5
shot chosen
# What it is for is chosen then; the last one used goes first.
key Down Return
eventually test -s "$work/shared/chosen.pdf"
key Escape
size() {
  pdfinfo "$1" | sed -n 's/^Page size: *\([0-9]*\)[.0-9]* x.*/\1/p'
}
[ "$(size "$work/shared/chosen.pdf")" -eq 198 ] || fail "it is not for a phone"
[ "$(size "$work/shared/Plan.pdf")" -eq 595 ] || fail "it is not for a page"
grep -q "^exports_for=phone$" "$HOME/.config/mandua/config" || fail "the choice was not remembered"
export_note
shot phone-first
key Escape

# The settings change its format, and only that.
printf '{"margin": 30, "header": "{title}"}' >"$notes/.mandua/pdf.json"
key ctrl+comma
eventually xdotool search --onlyvisible --name "^Settings$"
# The last section: paper, margin, size, numbers, contents, and the button that closes.
key End
key shift+Tab shift+Tab space
shot settings
key shift+Tab space
key shift+Tab Up
key shift+Tab Up
key shift+Tab Down Down
shot settings-changed
key Escape
python3 - "$notes/.mandua/pdf.json" <<'END' || fail "the settings did not change the format"
import json, sys
got = json.load(open(sys.argv[1]))
want = {"paper": "letter", "margin": 31, "text_size": 11, "footer": "",
        "contents": True, "header": "{title}"}
if got != want:
    sys.exit(f"{got} is not {want}")
END

# All notes go to one file, with what is on the screen, and come back.
xdotool mousemove 700 400 click 1
key ctrl+End
text "Also in the copy."
key ctrl+shift+p
text "save a copy"
key Return
sleep 0.7
shot copy-dialog
key ctrl+a
text "$work/shared/all.zip"
key Return
eventually test -s "$work/shared/all.zip"
shot copied
key Escape
python3 -c 'import sys, zipfile
sys.exit(b"Also in the copy" not in zipfile.ZipFile(sys.argv[1]).read("Plan.md"))' \
  "$work/shared/all.zip" || fail "the copy lacks the last edits"
rm "$notes/Plan.md"
key ctrl+shift+p
text "bring back"
key Return
sleep 0.7
key ctrl+a
text "$work/shared/all.zip"
key Return
eventually grep -q "Also in the copy" "$notes/Plan.md"
shot brought-back

# A mistake in the format is told, and nothing is written.
printf '{"paper": "A9"}' >"$notes/.mandua/pdf.json"
export_note
text "$work/shared/wrong"
# Phone, Page, Custom.
key Down Down Return
sleep 0.5
shot wrong
[ ! -e "$work/shared/wrong.pdf" ] || fail "it ignored a wrong format"
kill -0 "$pid" 2>/dev/null || fail "the app ended"
echo "gui export test passed"
