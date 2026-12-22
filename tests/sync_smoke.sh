#!/bin/sh
# Runs the real server and two devices using the CLI.
# Usage: sync_smoke.sh <mandua> <mandua-server>
set -eu

cli=$1
server=$2
work=$(mktemp -d)
pid=
cleanup() {
  [ -z "$pid" ] || kill "$pid" 2>/dev/null || true
  rm -rf -- "$work"
}
trap cleanup EXIT

fail() {
  echo "sync smoke test: $1" >&2
  exit 1
}

export MANDUA_TOKEN=smoke-test-token-0123456789
export MANDUA_PASSPHRASE="correct horse battery"
url=http://127.0.0.1:18787

"$server" "$work/server" --port 18787 >"$work/server.log" &
pid=$!
tries=50
until curl -s -o /dev/null "$url"; do
  tries=$((tries - 1))
  [ "$tries" -gt 0 ] || fail "the server did not start"
  sleep 0.1
done

mkdir "$work/a" "$work/b"
printf '# Hello from A\n' | "$cli" "$work/a" put hello
"$cli" "$work/a" sync setup "$url" >"$work/setup.log"
grep -q "Recovery key" "$work/setup.log" || fail "no recovery key shown"
"$cli" "$work/b" sync setup "$url" >/dev/null
[ "$("$cli" "$work/b" show hello)" = "# Hello from A" ] || fail "no download"

printf '# Changed on B\n' | "$cli" "$work/b" put hello
"$cli" "$work/b" sync >/dev/null
"$cli" "$work/a" sync >/dev/null
[ "$("$cli" "$work/a" show hello)" = "# Changed on B" ] || fail "no update"
[ "$("$cli" "$work/a" list)" = hello ] || fail "sync state listed as notes"
if grep -rq "Changed on B" "$work/server"; then
  fail "plaintext on the server"
fi

kill "$pid"
wait "$pid" || fail "the server did not stop cleanly"
pid=
if "$cli" "$work/a" sync >/dev/null 2>&1; then
  fail "synchronized without a server"
fi

echo "sync smoke test passed"
