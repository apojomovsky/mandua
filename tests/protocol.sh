#!/bin/sh
# Checks the model of adding and removing devices, and that it would notice a mistake: without
# one of the checks that the devices make, something has to be no longer true.
# Usage, inside the image of docker/protocol.Dockerfile: protocol.sh <model.pv>
set -eu

model=$1
work=$(mktemp -d)
trap 'rm -r -- "$work"' EXIT
eval "$(opam env)"

# One letter for each question, in their order: t if it is true.
answers() { timeout 300 proverif "$1" | sed -n 's/^Query .* is \(.\).*\.$/\1/p' | tr -d '\n'; }
fail() { echo "protocol test: $1" >&2; exit 1; }
# Without one line, or with another in its place.
spoil() {
  sed "$1" "$model" >"$work/$2.pv"
  if cmp -s "$model" "$work/$2.pv"; then fail "nothing to spoil for: $2"; fi
}

# The first three are what is promised. The last two only say that something happens at all.
expected=tttff
found=$(answers "$model")
[ "$found" = "$expected" ] || fail "expected $expected, and it is $found"
spoil '/^  if other <> thief then$/d' removed
[ "$(answers "$work/removed.pv")" != "$expected" ] || fail "it misses that the removed one gets the key"
spoil '/other: verifying) = check(theirs, j) in/s/check(theirs, j)/theirs/' membership
[ "$(answers "$work/membership.pv")" != "$expected" ] || fail "it misses that anybody can say they belong"
echo "protocol test passed"
