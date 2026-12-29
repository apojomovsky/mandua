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

export MANDUA_PASSPHRASE="correct horse battery"
url=https://127.0.0.1:18787

"$server" "$work/server" --port 18787 >"$work/server.log" &
pid=$!
tries=50
until curl -sk -o /dev/null "$url"; do
  tries=$((tries - 1))
  [ "$tries" -gt 0 ] || fail "the server did not start"
  sleep 0.1
done
new_code() {
  MANDUA_CODE=$("$server" "$work/server" code --address 127.0.0.1:18787)
  export MANDUA_CODE
}
new_code
[ "$(curl -sk -o /dev/null -w '%{http_code}' "$url/v1/objects")" = 401 ] ||
  fail "served without a token"
if curl -s -o /dev/null http://127.0.0.1:18787; then fail "speaks HTTP"; fi

mkdir "$work/a" "$work/b"
printf '# Hello from A\n' | "$cli" "$work/a" put hello
"$cli" "$work/a" sync setup >"$work/setup.log"
grep -q "Recovery key" "$work/setup.log" || fail "no recovery key shown"
if "$cli" "$work/b" sync setup >/dev/null 2>&1; then
  fail "a code connected two devices"
fi
new_code
"$cli" "$work/b" sync setup >/dev/null
[ "$("$cli" "$work/b" show hello)" = "# Hello from A" ] || fail "no download"

printf '# Changed on B\n' | "$cli" "$work/b" put hello
"$cli" "$work/b" sync >/dev/null
"$cli" "$work/a" sync >/dev/null
[ "$("$cli" "$work/a" show hello)" = "# Changed on B" ] || fail "no update"
# Setting up again for the same vault asks for no passphrase.
new_code
MANDUA_PASSPHRASE=wrong "$cli" "$work/a" sync setup >"$work/again.log"
grep -q "Sent 0, received 0" "$work/again.log" || fail "sent everything again"
if MANDUA_CODE="${MANDUA_CODE%?}" "$cli" "$work/c" sync setup 2>/dev/null; then
  fail "accepted a cut code"
fi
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

# Behind a proxy, which does the encryption.
MANDUA_TOKEN=smoke-test-token-0123456789
export MANDUA_TOKEN
if "$server" "$work/server" --port 18787 2>/dev/null; then
  fail "ignored a token that has no use"
fi
"$server" "$work/server" --port 18787 --http >"$work/server.log" &
pid=$!
tries=50
until curl -s -o /dev/null http://127.0.0.1:18787; do
  tries=$((tries - 1))
  [ "$tries" -gt 0 ] || fail "the server did not start with --http"
  sleep 0.1
done
mkdir "$work/d"
"$cli" "$work/d" sync setup http://127.0.0.1:18787 >/dev/null
[ "$("$cli" "$work/d" show hello)" = "# Changed on B" ] || fail "no HTTP"
kill "$pid"
wait "$pid" || true
pid=

echo "sync smoke test passed"
