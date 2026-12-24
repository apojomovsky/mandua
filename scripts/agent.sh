#!/bin/sh
# Installs what an AI agent needs to use the notes, on its computer or this one.
# Usage: TARGET=[user@host] agent.sh install|uninstall
# Meant to be run by make, which explains and passes the other variables.
set -eu

image=${AGENT_IMAGE:-mandua-agent:latest}
. "$(dirname "$0")/remote.sh"

own() {
  cat <<'EOF'
launcher=$HOME/.local/bin/mandua-mcp
# What the launcher says: `notes` or `image`.
chosen() {
  [ ! -f "$launcher" ] || sed -n "s/^$1='\(.*\)'\$/\1/p" "$launcher"
}
require_ours() {
  [ ! -e "$launcher" ] || grep -q "^# Made by make agent-install" "$launcher" ||
    fail "There is another $launcher there, which these commands did not write. \
Nothing was changed."
}
EOF
}

# Joins the server, asking for the secrets there: they are typed into the
# program, so nothing else sees them.
join() {
  again=
  if [ -t 0 ]; then again=-t; fi
  terminal=1 there sh -c 'exec docker run --rm -i $3 --init --network host \
    --user "$(id -u):$(id -g)" --read-only --tmpfs /tmp --cap-drop ALL \
    --security-opt no-new-privileges --security-opt label=disable \
    --mount "type=bind,source=$2,target=/notes" --entrypoint mandua \
    "$1" /notes sync setup' sh "$new" "$notes" "$again"
}

install_agent() {
  # Everything is checked before anything is changed.
  script "${DIR:-}" >"$work/plan" <<'EOF'
require_docker
require_platform "Mandu'a"
require_ours
notes=$(absolute "${1:-$(chosen notes)}")
[ -n "$1$(chosen notes)" ] || notes=$HOME/mandua-notes
while [ "$notes" != "${notes%/}" ]; do notes=${notes%/}; done
case $notes in
  *[,\"\']*) fail "The directory name cannot have commas or quotes." ;;
esac
# Also when reached through links or dots.
real=$(readlink -m "${notes:-/}")
case $(readlink -m "$HOME")/ in
  "${real%/}/"*) fail "All of ${notes:-/} would be sent to the server. Choose a \
DIR for the notes only." ;;
esac
require_writable "$notes"
state=new
if [ -f "$notes/.mandua/sync.sqlite" ]; then
  state=ready
elif [ -n "$(ls -A "$notes" 2>/dev/null)" ]; then
  state=files
fi
printf '%s\n' "$notes" "$state" "$launcher" \
  "$(chosen image)"
EOF
  notes=$(sed -n 1p "$work/plan")
  state=$(sed -n 2p "$work/plan")
  launcher=$(sed -n 3p "$work/plan")
  old=$(sed -n 4p "$work/plan")

  if [ -n "$target" ]; then
    echo "Copying Mandu'a to $place..."
    docker save "$image" | there docker load >/dev/null
  fi
  # These read nothing: what the user types is only for the program that asks.
  # A name of its own, as an image that loses its name can disappear.
  id=$(there docker image inspect -f '{{.Id}}' "$image" </dev/null)
  new=${image%:*}:$(echo "${id#*:}" | cut -c1-12)
  there docker tag "$image" "$new" </dev/null

  if [ "$state" != ready ] || [ -n "${SETUP:-}" ]; then
    there mkdir -p "$notes" </dev/null
    echo "The notes go in $notes there, which joins your server now."
    echo "The code is the one make server-install and make server-code print."
    [ "$state" != files ] || echo "That folder has files already: they will be \
combined with the notes of the server. Nothing is deleted."
    if ! join; then
      [ "$state" != ready ] || fail "It was not set up again, and stays as it was."
      # It also ends with an error if a file has to wait, which is not one here.
      there test -f "$notes/.mandua/sync.sqlite" </dev/null ||
        fail "It was not set up. Run the same command to try again."
    fi
  fi

  echo "Trying it as an agent would..."
  script "$new" "$notes" >"$work/answers" <<'EOF' || { keep_old; exit 1; }
mkdir -p "$(dirname "$launcher")"
cat >"$launcher.new" <<END
#!/bin/sh
# Starts the MCP server of Mandu'a over the notes, for an AI agent.
# Made by make agent-install, which replaces it.
set -eu
notes='$2'
image='$1'
if [ ! -f "\$notes/.mandua/sync.sqlite" ]; then
  echo "mandua: \$notes is not set up; run make agent-install again" >&2
  exit 1
fi
exec docker run --rm -i --init --network host --user "\$(id -u):\$(id -g)" \\
  --read-only --tmpfs /tmp --cap-drop ALL --security-opt no-new-privileges \\
  --security-opt label=disable --memory 512m --log-driver none \\
  --mount "type=bind,source=\$notes,target=/notes" \\
  -e MANDUA_HOST_NOTES="\$notes" -e MANDUA_HOST_HOME="\$HOME" \\
  "\$image" /notes "\$@"
END
chmod 755 "$launcher.new"
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}' \
  '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"sync_notes"}}' |
  "$launcher.new" || true
EOF
  if ! grep -q '"id":1,.*"serverInfo"' "$work/answers"; then
    keep_old
    fail "The program does not start there. What was installed before was kept."
  fi
  script "$new" "$image" <<'EOF'
mv "$launcher.new" "$launcher"
# Versions before; one that an agent still runs goes the next time.
docker images "${2%:*}" --format '{{.Repository}}:{{.Tag}}' |
  grep -vxF -e "$1" -e "$2" | xargs -r docker rmi >/dev/null 2>&1 || true
EOF

  arguments=
  option=
  if [ -n "${READ_ONLY:-}" ]; then
    arguments=', "args": ["--read-only"]'
    option=' --read-only'
  fi
  echo
  echo "Installed on $place, with the notes in $notes."
  echo
  echo "Add this to the configuration of the agent there:"
  echo "  {\"mcpServers\": {\"mandua\": {\"command\": \"$launcher\"$arguments}}}"
  echo "or, for Claude Code, run there:"
  echo "  claude mcp add --scope user mandua -- $launcher$option"
  echo
  [ -n "$option" ] || echo "For an agent that must not change notes, add the \
argument --read-only."
  echo "Agents already running have to be restarted."
  if ! grep -q '"id":2,.*"isError":false' "$work/answers"; then
    echo
    sed -n 's/.*"id":2.*"text":"\([^"]*\)".*/\1/p' \
      "$work/answers" >&2
    fail "It works, but could not synchronize just now, so notes may be old. If \
the server moved, run this again with SETUP=1 and its new code."
  fi
}

# Undoes what an installation that failed left behind.
keep_old() {
  script "$new" "$old" "$image" <<'EOF'
rm -f "$launcher.new"
[ -z "$2" ] || [ "$1" = "$2" ] || {
  docker tag "$2" "$3" || true
  docker rmi "$1" >/dev/null 2>&1 || true
}
EOF
}

uninstall_agent() {
  script "$image" <<'EOF'
require_docker
require_ours
[ -e "$launcher" ] || fail "Nothing is installed there."
notes=$(chosen notes)
used=$(chosen image)
rm -f "$launcher"
docker rmi "$1" >/dev/null 2>&1 || true
docker rmi "$used" >/dev/null 2>&1 || true
echo "Removed. The notes are still in $notes there, readable, with the key to \
synchronize them. Delete that folder if no app uses it either."
EOF
}

case ${1:-} in
  install) install_agent ;;
  uninstall) uninstall_agent ;;
  *) fail "Usage: agent.sh install|uninstall" ;;
esac
