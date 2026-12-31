#!/bin/sh
# The program that reminds with no app open, with a stand-in for the desktop.
# Usage: dbus-run-session -- remind_test.sh <build directory>
set -eu

build=$1
work=$(mktemp -d)
export HOME="$work/home"
unset XDG_CONFIG_HOME XDG_STATE_HOME MANDUA_HOST_NOTES MANDUA_HOST_HOME || true
notes=$HOME/mandua-notes
said=$work/said
mkdir -p "$notes/projects"
cleanup() {
  [ -z "${desktop:-}" ] || kill "$desktop" 2>/dev/null || true
  "$build/mandua-remind" off >/dev/null 2>&1 || true
  rm -rf -- "${work:?}"
}
trap cleanup EXIT

fail() {
  echo "reminders test: $1" >&2
  cat "$said" >&2
  cat "$notes/.mandua/reminders" >&2 || true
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

running() {
  # Of these notes, as other tests may have theirs.
  for each in /proc/[0-9]*; do
    [ "$(tr '\0' ' ' <"$each/cmdline" 2>/dev/null)" = "$build/mandua-remind run " ] || continue
    tr '\0' '\n' <"$each/environ" 2>/dev/null | grep -qxF "HOME=$HOME" || continue
    echo "${each#/proc/}"
  done
}
stopped() { [ -z "$(running)" ]; }
one() { [ "$(running | wc -l)" = 1 ]; }
at() { date -d "$1" '+due:%Y-%m-%d at:%H:%M'; }

mkfifo "$work/touch"
"$build/mandua-stand-in" <>"$work/touch" >"$said" &
desktop=$!

entry=$HOME/.config/autostart/mandua-remind.desktop
"$build/mandua-remind" status | grep -q "only while" || fail "it says it is on"
[ ! -e "$notes/.mandua" ] || fail "asking made something"
"$build/mandua-remind" on | grep -q "also when" || fail "it did not turn on"
eventually one
grep -qxF "Exec=\"$build/mandua-remind\" \"run\"" "$entry" || fail "$(cat "$entry")"
eventually test -s "$notes/.mandua/reminders"
[ ! -s "$said" ] || fail "it said something without tasks"

# A note that appears in a folder, with what markup would break.
echo "- [ ] Pay <b>rent</b> & sow $(at now)" >"$notes/projects/A & b.md"
eventually grep -q '^show 1 ' "$said"
grep -q '^show 1 .*sow | Today, ..:.. - A &amp; b | default Open done Done later In an hour$' "$said" ||
  fail "not what it should show"
# Another one takes its place, and tells nothing again.
first=$(running)
"$build/mandua-remind" on >/dev/null
replaced() { one && [ "$(running)" != "$first" ]; }
eventually replaced
sleep 1
[ "$(grep -c '^show' "$said")" = 1 ] || fail "it was told twice"

# Done from the notification, in a folder made meanwhile.
mkdir "$notes/new"
sleep 0.7
echo "- [ ] Water $(at now) every:day" >"$notes/new/Garden.md"
eventually grep -q '^show 2 Water' "$said"
echo "2 done" >"$work/touch"
eventually grep -q "due:$(date -d tomorrow +%F)" "$notes/new/Garden.md"
eventually grep -q '^close 2$' "$said"

# Later is told again only in an hour, and ticking takes away.
echo "- [ ] Call $(at now)" >"$notes/Phone.md"
eventually grep -q '^show 3 Call' "$said"
echo "3 later" >"$work/touch"
eventually grep -q '^waiting' "$notes/.mandua/reminders"
echo "- [ ] Weed $(at now)" >"$notes/Weeds.md"
eventually grep -q '^show 4 Weed' "$said"
sed -i 's/\[ \]/[x]/' "$notes/Weeds.md"
eventually grep -q '^close 4$' "$said"

# It waits for a time that has not come.
soon=$(($(date +%s) / 60 * 60 + 60))
if [ $((soon - $(date +%s))) -lt 15 ]; then soon=$((soon + 60)); fi
echo "- [ ] On time $(at "@$soon")" >"$notes/Phone.md"
sleep 1.5
if grep -q 'On time' "$said"; then fail "too early"; fi
# Meanwhile it does nothing, and is small.
pid=$(running)
# How often it woke up. Threads that end by themselves do not count.
wakes() {
  for each in /proc/"$pid"/task/*; do
    case $(cat "$each/comm" 2>/dev/null) in
      mandua-remind | gmain) grep '^voluntary' "$each/status" ;;
    esac
  done
}
# GLib tells of a change once more when two seconds have passed.
settled() {
  before=$(wakes)
  sleep 2.5
  [ "$(wakes)" = "$before" ]
}
eventually settled
while [ "$(date +%s)" -lt "$soon" ]; do
  now=$(wakes)
  # The minute may have come since.
  [ "$(date +%s)" -lt "$soon" ] || break
  [ "$now" = "$before" ] || fail "it worked while nothing happened"
  sleep 0.5
done
eventually grep -q 'On time' "$said"
[ "$(($(date +%s) - soon))" -le 2 ] || fail "too late"
own=$(awk '/^Private/ {sum += $2} END {print sum}' "/proc/$pid/smaps_rollup")
echo "memory of its own: $own kB"
[ "$own" -lt 15360 ] || fail "it takes $own kB"

# Off in the settings, on this computer.
echo "reminders=off" >"$notes/.mandua/settings"
sleep 1
echo "- [ ] Silent $(at now)" >"$notes/Phone.md"
sleep 1
if grep -q Silent "$said"; then fail "it reminds while off"; fi

# The user chooses other notes.
echo "reminders=on" >"$notes/.mandua/settings"
mkdir "$work/other"
"$build/mandua" folder "$work/other" >/dev/null
eventually test -s "$work/other/.mandua/reminders"
echo "- [ ] Elsewhere $(at now)" >"$work/other/There.md"
eventually grep -q Elsewhere "$said"

# The notes are on a disk that is not there yet when the session begins.
"$build/mandua-remind" off >/dev/null
eventually stopped
mv "$work/other" "$work/unplugged"
"$build/mandua-remind" on >/dev/null
sleep 1
one || fail "it did not wait for its folder"
[ ! -e "$work/other" ] || fail "it made the folder"
echo "- [ ] Plugged $(at now)" >"$work/unplugged/Disk.md"
mv "$work/unplugged" "$work/other"
tries=0
until grep -q Plugged "$said"; do
  tries=$((tries + 1))
  [ "$tries" -lt 100 ] || fail "it did not see its folder come back"
  sleep 0.1
done
# Turned off while it waits, it does not stay.
"$build/mandua-remind" off >/dev/null
eventually stopped
mv "$work/other" "$work/unplugged"
"$build/mandua-remind" on >/dev/null
sleep 1
one || fail "it did not wait again"
"$build/mandua-remind" off >/dev/null
sleep 6
stopped || fail "it waits although it is off"
mv "$work/unplugged" "$work/other"
"$build/mandua-remind" on >/dev/null
eventually one

"$build/mandua" remind off | grep -q "only while" || fail "it did not turn off"
eventually stopped
[ ! -e "$entry" ] || fail "its entry is still there"
echo "reminders test passed"
