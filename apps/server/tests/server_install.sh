#!/bin/sh
# Installs, updates, restores and removes a throwaway server with Docker here.
# TARGET may name a computer to do it through SSH instead.
# Usage: server_install.sh
set -eu

SERVER_NAME=mandua-server-test-$$
# Named alike, as the real ones are: Docker may take one for the other.
SERVER_IMAGE=$SERVER_NAME:latest
export SERVER_NAME SERVER_IMAGE
broken=mandua-server-test-broken:$$
# On disk: the server refuses to keep data in memory, as /tmp may be.
work=$(mktemp -d "$PWD/.build/server-test-XXXXXX")
data="$work/the data"
port=18791
ADDRESS=${ADDRESS:-127.0.0.1}
export ADDRESS

cleanup() {
  docker rm -f "$SERVER_NAME" "$SERVER_NAME-before" "$SERVER_NAME-port" \
    >/dev/null 2>&1 || true
  docker rmi "$SERVER_IMAGE" "$broken" >/dev/null 2>&1 || true
  rm -rf -- "$work"
}
trap cleanup EXIT

fail() {
  echo "server install test: $1" >&2
  [ ! -s "$work/log" ] || sed 's/^/  /' "$work/log" >&2
  exit 1
}

server() {
  sh scripts/server.sh "$@"
}

# Prepares the image as `make server-image` does, without rebuilding.
make --no-print-directory -s server-image SERVER_IMAGE="$SERVER_IMAGE" \
  >/dev/null
printf 'FROM %s\nENTRYPOINT ["mandua-server", "--broken"]\n' "$SERVER_IMAGE" |
  docker build -q -t "$broken" - >/dev/null

device() {
  mkdir -p "$work/device-home"
  docker run --rm --network host --user "$(id -u):$(id -g)" -e HOME="$work/device-home" \
    -e MANDUA_CODE -e MANDUA_PASSPHRASE="correct horse battery" \
    -v "$PWD:/workspace" -v "$work:$work" -w /workspace \
    "$(make -s print-image)" .build/mandua "$@"
}

if server code 2>/dev/null; then fail "found a server before installing"; fi

# Nor is a second one made by mistake, for notes that have theirs elsewhere.
if KNOWN=notes.example.org DATA="$data" PORT=$port server install >"$work/log" 2>&1 </dev/null; then
  fail "made a second one without asking"
fi
grep -q "@notes.example.org" "$work/log" || fail "did not tell how to update the other"
[ ! -e "$data" ] || fail "made the directory of a second one"
if KNOWN=notes.example.org server code 2>"$work/log"; then fail "found one here"; fi
grep -q "Yours is at notes.example.org" "$work/log" || fail "did not tell where it is"

# Refusals change nothing.
if DATA=/proc/nowhere PORT=$port server install 2>"$work/log"; then
  fail "accepted a directory it cannot write to"
fi
grep -q "cannot write" "$work/log" || fail "did not explain the directory"
docker run -d --name "$SERVER_NAME-port" -p "127.0.0.1:$port:8787" \
  -e MANDUA_TOKEN=0123456789abcdef --entrypoint sleep "$SERVER_IMAGE" 60 \
  >/dev/null
if DATA="$data" PORT=$port server install 2>"$work/log"; then
  fail "accepted a port in use"
fi
grep -q "Port $port is in use" "$work/log" || fail "did not explain the port"
[ ! -e "$data" ] || fail "made the directory before checking everything"
docker rm -f "$SERVER_NAME-port" >/dev/null

DATA="$data" PORT=$port server install >"$work/log" || {
  cat "$work/log"
  fail "could not install"
}
grep -q "This computer reaches it" "$work/log" || fail "not reached"
[ "$(stat -c %a "$data")" = 700 ] || fail "others can look into the directory"
MANDUA_CODE=$(grep -o 'mandua://[^ ]*' "$work/log") || fail "printed no code"
export MANDUA_CODE
[ "$(server code)" != "$MANDUA_CODE" ] || fail "gave the same code twice"
if docker container inspect "$SERVER_NAME" | grep -qF "${MANDUA_CODE#*#}"; then
  fail "Docker knows the code"
fi

mkdir "$work/a" "$work/b"
echo "# One" >"$work/a/note.md"
device "$work/a" sync setup >/dev/null 2>&1 || fail "a device could not join"
FILE="$work/copy.sqlite" server backup >/dev/null || fail "no backup"
if FILE="$work/copy.sqlite" server backup 2>/dev/null; then
  fail "overwrote a backup"
fi
echo "# Two" >"$work/a/note.md"
device "$work/a" sync >/dev/null || fail "did not synchronize"

# Updating keeps the choices, the data and the devices.
first=$(docker container inspect -f '{{.Id}}' "$SERVER_NAME")
server install >"$work/log" || fail "could not update"
grep -q "go on by themselves" "$work/log" || fail "did not say what the devices do"
if grep -q "mandua://" "$work/log"; then fail "showed the code for nothing"; fi
[ "$first" != "$(docker container inspect -f '{{.Id}}' "$SERVER_NAME")" ] ||
  fail "did not update"
device "$work/a" sync >/dev/null || fail "did not synchronize once updated"
if DATA="$work/elsewhere" server install 2>/dev/null; then
  fail "left the data behind"
fi

# An update that does not start leaves the version before running.
if SERVER_IMAGE=$broken server install >/dev/null 2>"$work/log"; then
  fail "a broken version was installed"
fi
grep -q "running again" "$work/log" || fail "did not say what runs now"
sleep 1
device "$work/a" sync >/dev/null || fail "a failed update stopped the server"

# So does one that was interrupted.
docker stop "$SERVER_NAME" >/dev/null
docker rename "$SERVER_NAME" "$SERVER_NAME-before"
server code >/dev/null || fail "did not recover"
sleep 1

echo "not a backup" >"$work/junk"
if FILE="$work/junk" server restore 2>/dev/null; then fail "restored junk"; fi
sleep 1
device "$work/a" sync >/dev/null || fail "a refused restore stopped the server"
FILE="$work/copy.sqlite" server restore >/dev/null || fail "could not restore"
sleep 1
if device "$work/b" sync setup >/dev/null 2>&1; then fail "a code served twice"; fi
MANDUA_CODE=$(server code)
device "$work/b" sync setup >/dev/null 2>&1 || fail "a new code did not serve"
[ "$(cat "$work/b/note.md")" = "# One" ] || fail "did not go back"
device "$work/a" sync >/dev/null || fail "forgot a device of the copy"

server uninstall >/dev/null || fail "could not uninstall"

# A new server offers to connect the notes of this computer, with its code.
offer() {
  make --no-print-directory -s server-image SERVER_IMAGE="$SERVER_IMAGE" >/dev/null
  echo "$1" | NOTES="$work/c" DATA="$work/second" PORT=$port \
    CONNECT='printf %s "$MANDUA_CODE" >"$NOTES/code"' \
    script -qec "sh scripts/server.sh install" /dev/null >"$work/log" 2>&1
}
mkdir "$work/c"
offer n || fail "could not install a second one"
[ ! -e "$work/c/code" ] || fail "connected the notes after a no"
server uninstall >/dev/null
offer y || fail "could not install a second one"
grep -q "^mandua://" "$work/c/code" || fail "did not connect the notes"
server uninstall >/dev/null
if docker container inspect "$SERVER_NAME" >/dev/null 2>&1; then fail "still there"; fi
[ -f "$data/server.sqlite" ] || fail "uninstalling removed the data"
[ ! -e "$data/.incoming.sqlite" ] || fail "left a copy behind"

echo "server install test passed"
