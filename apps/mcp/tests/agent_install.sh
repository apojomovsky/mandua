#!/bin/sh
# Installs, uses, updates and removes what agents need, against a throwaway
# server and home directory. The second half goes through a stand-in for SSH.
# Usage: agent_install.sh
set -eu

SERVER_NAME=mandua-agent-test-$$
SERVER_IMAGE=$SERVER_NAME-server:latest
AGENT_IMAGE=$SERVER_NAME:latest
export SERVER_NAME SERVER_IMAGE AGENT_IMAGE
mkdir -p .build
work=$(mktemp -d "$PWD/.build/agent-test-XXXXXX")
port=18792
passphrase="correct horse 'battery'"
dev=$(make -s print-image)
# Docker finds its configuration through the home directory, which changes here.
DOCKER_CONFIG=${DOCKER_CONFIG:-$HOME/.docker}
export DOCKER_CONFIG

# Remembers one entry, as Claude Code does.
claude_entry=$work/claude-entry
export claude_entry
mkdir "$work/bin"
cat >"$work/bin/claude" <<'END'
#!/bin/sh
case "$1 $2" in
  "mcp get")
    [ -s "$claude_entry" ] || exit 1
    read -r command arguments <"$claude_entry"
    printf 'mandua:\n  Scope: User config\n  Command: %s\n  Args: %s\n' "$command" "$arguments"
    ;;
  "mcp add") shift 6 && echo "$*" >"$claude_entry" ;;
  "mcp remove") rm "$claude_entry" ;;
esac
END
chmod 755 "$work/bin/claude"
PATH=$work/bin:$PATH

cleanup() {
  docker rm -f "${real_server:-$SERVER_NAME}" >/dev/null 2>&1 || true
  docker images "${AGENT_IMAGE%:*}" --format '{{.Repository}}:{{.Tag}}' |
    xargs -r docker rmi -f >/dev/null 2>&1 || true
  docker rmi "$SERVER_IMAGE" >/dev/null 2>&1 || true
  rm -rf -- "$work"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

fail() {
  echo "agent install test: $1" >&2
  [ ! -s "$work/log" ] || sed 's/^/  /' "$work/log" >&2
  exit 1
}

agent() {
  HOME="$home" sh scripts/agent.sh "$@"
}

device() {
  mkdir -p "$work/device-home"
  docker run --rm -i --network host --user "$(id -u):$(id -g)" -e HOME="$work/device-home" \
    -e MANDUA_CODE -e MANDUA_PASSPHRASE="$passphrase" \
    -v "$PWD:/workspace" -v "$work:$work" -w /workspace \
    "$dev" .build/mandua "$@"
}

# Calls one tool as an agent would, printing the answer.
ask() {
  printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}' \
    "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"$1\",\"arguments\":$2}}" |
    HOME="$home" "$home/.local/bin/mandua-mcp" $3 | grep '"id":2'
}

says() {
  grep -q "$1" "$work/log" || fail "$2"
}

make --no-print-directory -s server-image agent-image \
  SERVER_IMAGE="$SERVER_IMAGE" AGENT_IMAGE="$AGENT_IMAGE" >/dev/null
DATA="$work/server" PORT=$port ADDRESS=127.0.0.1 sh scripts/server.sh install \
  >"$work/log" || fail "no server"
new_code() {
  MANDUA_CODE=$(SERVER_NAME=${real_server:-$SERVER_NAME} sh scripts/server.sh code)
  export MANDUA_CODE
}
new_code
mkdir "$work/laptop" "$work/home" "$work/far home"
home=$work/home
notes=$home/mandua-notes
echo "# Plan" >"$work/laptop/plan.md"
device "$work/laptop" sync setup >/dev/null 2>&1 || fail "no device"

# Readable notes on the computer of the server need a yes.
if agent install >"$work/log" 2>&1 </dev/null; then
  fail "did not ask before putting notes beside the server"
fi
says "sync server is on that computer too" "did not explain what that means"
[ -z "$(ls -A "$home")" ] || fail "changed something before asking"
# As if the server was elsewhere, from here on.
real_server=$SERVER_NAME
SERVER_NAME=mandua-no-server-$$
new_code

# Refusals change nothing.
for directory in "~" / "$work"; do
  if DIR=$directory agent install >"$work/log" 2>&1 </dev/null; then
    fail "would send all of $directory"
  fi
  says "would be sent" "did not explain why $directory is refused"
done
if DIR=/proc/nowhere agent install >"$work/log" 2>&1 </dev/null; then
  fail "accepted a directory it cannot write to"
fi
says "cannot write" "did not explain the directory"
[ -z "$(ls -A "$home")" ] || fail "changed something before checking everything"
mkdir -p "$home/.local/bin"
echo "echo mine" >"$home/.local/bin/mandua-mcp"
if agent install >"$work/log" 2>&1 </dev/null; then fail "replaced a file"; fi
if agent uninstall >"$work/log" 2>&1; then fail "removed a file"; fi
[ "$(cat "$home/.local/bin/mandua-mcp")" = "echo mine" ] || fail "changed a file"
rm "$home/.local/bin/mandua-mcp"
if printf '%s\n' "$MANDUA_CODE" wrong | agent install >"$work/log" 2>&1; then
  fail "accepted a wrong passphrase"
fi
says "was not set up" "did not explain that it was not set up"
[ ! -e "$home/.local/bin/mandua-mcp" ] || fail "installed without a server"

mkdir -p "$notes"
echo "# Mine" >"$notes/mine.md"
printf '%s\n' "$MANDUA_CODE" "$passphrase" | agent install >"$work/log" 2>&1 ||
  fail "could not install"
says "has files already" "did not say that files are combined"
says "\"command\": \"$home/.local/bin/mandua-mcp\"}" "no configuration"
says "run this ON this computer" "did not say where to run it"
[ ! -e "$claude_entry" ] || fail "changed Claude Code without asking"
if grep -q "synchronize just now" "$work/log"; then fail "not synchronized"; fi
if grep -qF -e "${MANDUA_CODE#*#}" -e "$passphrase" \
  "$home/.local/bin/mandua-mcp" "$work/log"; then
  fail "a secret was written down"
fi

# Both ways: what the agent writes, and what it finds in its first answer.
ask create_note '{"name":"from agent","content":"hello"}' "" >"$work/log"
says '"isError":false' "the agent could not write"
echo "# Plan for the trip" >"$work/laptop/plan.md"
# The key is not beside the notes there, and only its owner can read it.
[ "$(stat -c %a "$home/.local/state/mandua/connections")" = 700 ] ||
  fail "the key to the notes is not in its place"
device "$work/laptop" sync >/dev/null || fail "the device did not synchronize"
[ "$(cat "$work/laptop/from agent.md")" = hello ] || fail "nothing arrived"
[ -f "$work/laptop/mine.md" ] || fail "the files of the folder were not combined"
ask read_note '{"id":"plan"}' "" >"$work/log"
says "for the trip" "the first answer was old"
if grep -q warning "$work/log"; then fail "warned for nothing"; fi

# `%PDF-` in base64, from a program that has to be there with its fonts.
ask export_pdf '{"id":"plan"}' --read-only >"$work/log"
says '"blob":"JVBERi' "the agent could not export a note"
ask trash_note '{"id":"plan"}' --read-only >"$work/log"
says "read-only" "a read-only agent could change notes"
[ -f "$notes/plan.md" ] || fail "a read-only agent removed a note"

# Updating asks nothing, and leaves one image.
docker build -q -t "$AGENT_IMAGE" - \
  >/dev/null <<END
FROM $AGENT_IMAGE
ENV NEWER=1
END
before=$(grep ^image= "$home/.local/bin/mandua-mcp")
echo n | READ_ONLY=1 HOME=$home script -qec "sh scripts/agent.sh install" /dev/null \
  >"$work/log" 2>&1 || fail "could not update"
[ ! -e "$claude_entry" ] || fail "did not take a no"
says '"args": \["--read-only"\]' "no read-only configuration"
[ "$before" != "$(grep ^image= "$home/.local/bin/mandua-mcp")" ] || fail "not updated"

[ "$(docker images -q "${AGENT_IMAGE%:*}" | sort -u | wc -l)" = 1 ] || fail "left images"

# Claude Code is told once, and only another entry is replaced.
YES=1 agent install >"$work/log" 2>&1 </dev/null || fail "could not add it"
[ "$(cat "$claude_entry")" = "$home/.local/bin/mandua-mcp" ] || fail "not in Claude Code"
agent install >"$work/log" 2>&1 </dev/null || fail "could not repeat it"
says "Claude Code on this computer has Mandu'a" "did not see its own entry"
echo "/elsewhere/mandua-mcp /notes" >"$claude_entry"
agent install >"$work/log" 2>&1 </dev/null || fail "could not repeat it"
says "uses another Mandu'a: /elsewhere/mandua-mcp /notes" "did not tell of another"
grep -q elsewhere "$claude_entry" || fail "replaced an entry without asking"
echo "$home/.local/bin/mandua-mcp" >"$claude_entry"

# A version that does not start is not kept.
good=$(docker image inspect -f '{{.Id}}' "$AGENT_IMAGE")
docker build -q -t "$AGENT_IMAGE" - \
  >/dev/null <<END
FROM $AGENT_IMAGE
ENTRYPOINT ["false"]
END
if agent install >"$work/log" 2>&1 </dev/null; then fail "installed a broken one"; fi
says "was kept" "did not say what is installed"
[ "$good" = "$(docker image inspect -f '{{.Id}}' "$AGENT_IMAGE")" ] ||
  fail "the image before was not kept"
ask read_note '{"id":"plan"}' "" >"$work/log"
says "for the trip" "a failed update broke it"
# The vault is the same, so only the code is asked for.
new_code
printf "%s\n" "$MANDUA_CODE" | SETUP=1 agent install >"$work/log" 2>&1 ||
  fail "could not set up again"

# Without the server, answers still come, and say so.
docker stop "$real_server" >/dev/null
start=$(date +%s)
ask read_note '{"id":"plan"}' "" >"$work/log"
[ $(($(date +%s) - start)) -lt 20 ] || fail "waited too long for the server"
says '"isError":false' "no answer without the server"
says '"warning":' "did not warn that notes may be old"
if agent install >"$work/log" 2>&1 </dev/null; then fail "did not tell"; fi
says "could not synchronize just now" "did not explain what failed"
docker start "$real_server" >/dev/null

YES=1 agent uninstall >"$work/log" || fail "could not uninstall"
[ ! -e "$claude_entry" ] || fail "still in Claude Code"
[ ! -e "$home/.local/bin/mandua-mcp" ] || fail "still there"
[ -f "$notes/plan.md" ] || fail "uninstalling removed the notes"
[ -z "$(docker images -q "${AGENT_IMAGE%:*}")" ] || fail "left an image"

# On another computer: the same, through a command line of that computer.
make --no-print-directory -s agent-image AGENT_IMAGE="$AGENT_IMAGE" >/dev/null
cat >"$work/bin/ssh" <<'END'
#!/bin/sh
for line in "$@"; do
  if [ "$line" = exit ]; then exit 0; fi
done
cd "$FAR_HOME" && HOME=$FAR_HOME exec sh -c "$line"
END
chmod 755 "$work/bin/ssh"
home="$work/far home"
new_code
printf '%s\n' "$MANDUA_CODE" "$passphrase" |
  FAR_HOME=$home PATH="$work/bin:$PATH" TARGET=me@far DIR="my notes" \
    sh scripts/agent.sh install >"$work/log" 2>&1 || fail "not through SSH"
says "Installed on me@far, with the notes in $home/my notes" "elsewhere"
ask read_note '{"id":"from agent"}' "" >"$work/log"
says hello "the other computer has no notes"
FAR_HOME=$home PATH="$work/bin:$PATH" TARGET=me@far \
  sh scripts/agent.sh uninstall >"$work/log" || fail "not removed through SSH"

echo "agent install test passed"
