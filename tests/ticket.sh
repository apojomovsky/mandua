#!/bin/sh
# Tests scripts/ticket.sh with a stand-in for GitHub, which keeps the claims in files.
set -eu

script=$(cd "$(dirname "$0")/.." && pwd)/scripts/ticket.sh
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
export HOME="$work" GIT_CONFIG_NOSYSTEM=1 PATH="$work/bin:$PATH" CLAIMS="$work/claims"

fail() {
  echo "ticket test: $1" >&2
  exit 1
}
refused() {
  wanted=$1
  shift
  if sh "$script" "$@" >said 2>&1; then fail "$* was accepted"; fi
  grep -q "$wanted" said || fail "$* says: $(cat said)"
}

mkdir bin claims
cat >bin/gh <<'END'
#!/bin/sh
# The answers are as they are after --jq.
case "$*" in
  *git/matching-refs*) ls "$CLAIMS" ;;
  *"state=open"*)
    printf '7\t0\tpriority:low\t0.2.0 Two\tseven\n8\t0\tpriority:high\t0.2.0 Two\teight\n'
    printf '9\t1\tpriority:high\t0.2.0 Two\tnine\n10\t0\tneeds-decision,priority:high\t-\tten\n'
    printf '11\t0\tpriority:normal\t0.10.0 Ten\televen\n13\t0\tpriority:high\t-\tthirteen\n'
    ;;
  *commits/master*) echo abc ;;
  *"POST"*git/refs*)
    id=$(echo "$*" | sed 's|.*refs/claims/\([0-9]*\).*|\1|')
    mkdir "$CLAIMS/$id" 2>/dev/null || { echo "Reference already exists" >&2; exit 1; }
    ;;
  *"DELETE"*git/refs*) rmdir "$CLAIMS/${3##*/}" "$CLAIMS/${4##*/}" 2>/dev/null || true ;;
  *"POST"*) echo "$*" >>"$CLAIMS/../posted" ;;
  *"DELETE"*) ;;
  *issues/9\ *) printf 'open\t1\t\n' ;;
  *issues/10\ *) printf 'open\t0\tneeds-decision\n' ;;
  *issues/12\ *) printf 'closed\t0\t\n' ;;
  *issues/*) printf 'open\t0\tenhancement\n' ;;
esac
END
chmod +x bin/gh
export TICKET_BOARD=true
git init -q -b master repo
cd repo

# The next release first, and in it the most urgent; without those that wait for something.
wanted="#8 0.2.0 high: eight|#7 0.2.0 low: seven|#11 0.10.0 normal: eleven|#13 - high: thirteen|"
[ "$(sh "$script" next | tr '\n' '|')" = "$wanted" ] ||
  fail "next says: $(sh "$script" next)"

refused "named after the ticket" claim 8
git checkout -q -b feat/8-eight
sh "$script" claim 8 >/dev/null || fail "a free one cannot be claimed"
grep -q 'Claimed for the branch `feat/8-eight`' "$work/posted" || fail "nobody is told"
sh "$script" next | grep -q '#8' && fail "one that was claimed is still offered"
refused "is taken" claim 8
refused "named after the ticket" claim 7

git checkout -q -b fix/9-nine && refused "waits for another" claim 9
git checkout -q -b fix/10-ten && refused "waits for an answer" claim 10
git checkout -q -b fix/12-twelve && refused "is closed" claim 12
[ "$(ls "$CLAIMS")" = 8 ] || fail "something was claimed in vain"

sh "$script" release 8 >/dev/null
sh "$script" next | grep -q '#8' || fail "one that was released is not offered"
refused "number of the ticket" claim eight
refused "Usage" steal 8
echo "ticket test passed"
