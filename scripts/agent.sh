#!/bin/sh
# Installs what an AI agent needs to use the notes, on its computer or this one.
# Usage: TARGET=[user@host] agent.sh install|uninstall|here|leave
# `here` and `leave` are for this computer, without Docker, once installed.
# Meant to be run by make, which explains and passes the other variables.
set -eu

image=${AGENT_IMAGE:-mandua-agent:latest}
server=${SERVER_NAME:-mandua-server}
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
    --mount "type=bind,source=$2,target=/notes" \
    --mount "type=bind,source=$4,target=/state/mandua" \
    -e XDG_STATE_HOME=/state --entrypoint mandua \
    "$1" /notes sync setup' sh "$new" "$notes" "$again" "$secrets"
}

install_agent() {
  prepare agent
  # Everything is checked before anything is changed.
  script "${DIR:-}" "$server" >"$work/plan" <<'EOF'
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
folder for the notes only, with $(option DIR)." ;;
esac
secrets=${XDG_STATE_HOME:-$HOME/.local/state}/mandua
case $secrets in
  *[,\"\']*) fail "$secrets, for the key to the notes, cannot have commas or quotes." ;;
esac
require_writable "$notes"
require_writable "$secrets"
state=new
if [ -f "$notes/.mandua/sync.sqlite" ]; then
  state=ready
elif [ -n "$(ls -A "$notes" 2>/dev/null)" ]; then
  state=files
fi
printf '%s\n' "$notes" "$state" "$launcher" \
  "$(chosen image)" "$(docker container inspect \
    -f '{{index .Config.Labels "mandua.directory"}}' "$2" 2>/dev/null || true)" \
  "$secrets"
EOF
  notes=$(sed -n 1p "$work/plan")
  state=$(sed -n 2p "$work/plan")
  launcher=$(sed -n 3p "$work/plan")
  old=$(sed -n 4p "$work/plan")
  secrets=$(sed -n 6p "$work/plan")
  if [ -n "$(sed -n 5p "$work/plan")" ] && [ "$state" != ready ]; then
    echo "Your sync server is on that computer too. Until now it only holds encrypted"
    echo "notes. An agent needs them readable, so whoever gets into that computer could"
    echo "then read them all."
    confirm "Put readable notes on $place?" n ||
      fail "Nothing was changed. Use another computer, or accept with $(option_here YES)."
  fi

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
    there mkdir -p "$notes" "$secrets" </dev/null
    echo "The notes go in $notes there, which joins your server now."
    echo "The code is the one of your server, which $(target= suggest server code) shows"
    echo "(add the name of the computer it is on), or Add Another Device in the app."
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
  script "$new" "$notes" "$secrets" >"$work/answers" <<'EOF' || { keep_old; exit 1; }
mkdir -p "$(dirname "$launcher")"
cat >"$launcher.new" <<END
#!/bin/sh
# Starts the MCP server of Mandu'a over the notes, for an AI agent.
# Made by make agent-install or mandua agent install, which replace it.
set -eu
notes='$2'
image='$1'
secrets='$3'
if [ ! -f "\$notes/.mandua/sync.sqlite" ]; then
  echo "mandua: \$notes is not connected to a server; install the agent again" >&2
  exit 1
fi
config=\${XDG_CONFIG_HOME:-\$HOME/.config}/mandua
mkdir -p "\$secrets" "\$config"
exec docker run --rm -i --init --network host --user "\$(id -u):\$(id -g)" \\
  --read-only --tmpfs /tmp --cap-drop ALL --security-opt no-new-privileges \\
  --security-opt label=disable --memory 512m --log-driver none \\
  --mount "type=bind,source=\$notes,target=/notes" \\
  --mount "type=bind,source=\$secrets,target=/state/mandua" \\
  --mount "type=bind,source=\$config,target=/config/mandua,readonly" \\
  -e XDG_STATE_HOME=/state -e XDG_CONFIG_HOME=/config \\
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

  echo
  echo "Installed on $place, with the notes in $notes."
  # shellcheck disable=SC2086
  register "$launcher" ${READ_ONLY:+--read-only}
  if ! grep -q '"id":2,.*"isError":false' "$work/answers"; then
    echo
    sed -n 's/.*"id":2.*"text":"\([^"]*\)".*/\1/p' \
      "$work/answers" >&2
    fail "It works, but could not synchronize just now, so notes may be old. If \
the server moved, run this again with $(option_here SETUP) and its new code."
  fi
}

option_here() {
  if [ -n "${MANDUA_COMMAND:-}" ]; then
    echo "--$(echo "$1" | tr 'A-Z_' 'a-z-')"
  else
    echo "$1=1"
  fi
}

# Runs the command line of Claude Code there, if there is one: prints what
# happened to its entry for Mandu'a. Usage: claude_code state|add|remove <words>
claude_code() {
  there sh -s -- "$@" <<'EOF'
action=$1
shift
claude=$(command -v claude || true)
for place in "$HOME/.local/bin/claude" "$HOME/.claude/local/claude"; do
  [ -n "$claude" ] || [ ! -x "$place" ] || claude=$place
done
[ -n "$claude" ] || { echo missing; exit; }
case $action in
  state)
    now=$("$claude" mcp get mandua </dev/null 2>/dev/null) || { echo none; exit; }
    command=$(echo "$now" | sed -n 's/^ *Command: //p')
    arguments=$(echo "$now" | sed -n 's/^ *Args: *//p')
    if [ "$command${arguments:+ $arguments}" = "$*" ]; then
      echo same
    else
      echo "other $command${arguments:+ $arguments}"
    fi
    ;;
  add)
    "$claude" mcp remove --scope user mandua </dev/null >/dev/null 2>&1 || true
    if "$claude" mcp add --scope user mandua -- "$@" </dev/null >/dev/null 2>&1; then
      echo done
    else
      echo failed
    fi
    ;;
  remove)
    if "$claude" mcp remove --scope user mandua </dev/null >/dev/null 2>&1; then
      echo done
    else
      echo failed
    fi
    ;;
esac
EOF
}

# Adds a command to Claude Code where it runs, or tells how to.
register() {
  now=$(claude_code state "$@")
  added=
  case $now in
    same) added=already ;;
    none)
      if confirm "Add Mandu'a to Claude Code on $place?" y; then added=ask; fi
      ;;
    other*)
      echo "Claude Code on $place uses another Mandu'a: ${now#other }"
      if confirm "Use this one instead?" y; then added=ask; fi
      ;;
  esac
  if [ "$added" = ask ]; then
    [ "$(claude_code add "$@")" = done ] || {
      echo "Claude Code did not take it."
      added=
    }
  fi
  echo
  if [ -n "$added" ]; then
    echo "Claude Code on $place has Mandu'a. Sessions already open have to be restarted."
    return
  fi
  list=
  command=$1
  shift
  for word in "$@"; do list="$list${list:+, }\"$word\""; done
  echo "For the agent ON $place, add this to its configuration:"
  echo "  {\"mcpServers\": {\"mandua\": {\"command\": \"$command\"${list:+, \"args\": [$list]}}}}"
  echo "or, for Claude Code, run this ON $place:"
  echo "  claude mcp add --scope user mandua -- $command${*:+ $*}"
}

# Takes it out of Claude Code, if it is what it uses.
unregister() {
  now=$(claude_code state "$@")
  case $now in
    same | "other $1"*) ;;
    *) return 0 ;;
  esac
  if confirm "Remove Mandu'a from Claude Code on $place too?" y &&
    [ "$(claude_code remove)" = done ]; then
    echo "Removed from Claude Code."
  else
    echo "Claude Code on $place still lists it. To remove it, run this there:"
    echo "  claude mcp remove --scope user mandua"
  fi
}

# For agents of this computer, which use the installed program itself.
install_here() {
  echo "Agents will use the notes in $NOTES."
  if [ ! -f "$NOTES/.mandua/sync.sqlite" ]; then
    echo "They are on this computer only: other devices do not get them."
    if [ -t 0 ] && confirm "Connect them to your server now?" n; then
      sh -c "$CONNECT" || fail "Not connected. Run the same command to try again."
    fi
  fi
  # shellcheck disable=SC2086
  register "$MANDUA_COMMAND" mcp ${READ_ONLY:+--read-only} ${DIR:+"$NOTES"}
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
  launcher=$(script <<'EOF'
require_ours
echo "$launcher"
EOF
  )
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
  unregister "$launcher"
}

case ${1:-} in
  install) install_agent ;;
  uninstall) uninstall_agent ;;
  here) install_here ;;
  leave) unregister "$MANDUA_COMMAND" ;;
  *) fail "Usage: agent.sh install|uninstall" ;;
esac
