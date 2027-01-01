#!/bin/sh
# Manages the synchronization server of another computer, or of this one.
# Usage: TARGET=[user@host] server.sh install|code|backup|restore|uninstall
# Meant to be run by make, which explains and passes the other variables.
set -eu

name=${SERVER_NAME:-mandua-server}
image=${SERVER_IMAGE:-mandua-server:latest}
. "$(dirname "$0")/remote.sh"

own() {
  cat <<'EOF'
# What was chosen when the server was installed.
chosen() {
  docker container inspect -f "{{index .Config.Labels \"mandua.$2\"}}" "$1" 2>/dev/null
}
installed() {
  docker container inspect "$1" >/dev/null 2>&1 || return 1
  [ -n "$(chosen "$1" directory)" ] || fail "There is another container called \
$1, which these commands did not make. Nothing was changed."
}
require() {
  require_docker
  # An update that was interrupted.
  if ! docker container inspect "$1" >/dev/null 2>&1 && installed "$1-before"; then
    docker rename "$1-before" "$1"
    docker start "$1" >/dev/null
  fi
}
# Runs the server program once on a data directory.
tool() {
  directory=$1
  with=$2
  shift 2
  docker run --rm --user "$(id -u):$(id -g)" --security-opt label=disable \
    --mount "type=bind,source=$directory,target=/data" \
    --entrypoint mandua-server "$with" /data "$@"
}
EOF
}

# Where the notes of this computer are kept already, if the address of a computer.
known=${KNOWN:-}

require_installed() {
  script "$name" <<'EOF' && return
require "$1"
installed "$1" || fail "No server is installed there."
EOF
  [ -n "$target" ] || [ -z "$known" ] ||
    echo "Yours is at $known. Add your user there, as in $(whoami)@$known" >&2
  exit 1
}

# Without a name it is for this computer, which may be a mistake.
confirm_here() {
  [ -z "$target" ] && [ -n "$known" ] && [ "$known" != "$address" ] || return 0
  echo "Your notes are kept already by the always-on device at $known."
  echo "To update that one: mandua server install $(whoami)@$known"
  echo "(or the user that you have there, if it is another)"
  confirm "Install a second one, on this computer?" n ||
    fail "Nothing was changed."
}

print_code() {
  script "$name" "$image" "${ADDRESS:-}" <<'EOF'
address=${3:-$(chosen "$1" address)}
case $address in
  *]:* | *]) ;;
  *:*:*) address="[$address]" ;;
esac
port=$(chosen "$1" port)
case $address in
  *]) address=$address:$port ;;
  *]:* | *:*) ;;
  *) address=$address:$port ;;
esac
tool "$(chosen "$1" directory)" "$2" code --address "$address"
EOF
}

install_server() {
  prepare server
  # Everything is checked before anything is changed.
  script "$name" "${DATA:-}" "${PORT:-}" "${ADDRESS:-}" "${LISTEN:-}" \
    >"$work/plan" <<'EOF'
require "$1"
data=$2 port=$3 address=$4 listen=$5 state=new
require_platform "The server"
if installed "$1"; then
  state=update
  before=$(chosen "$1" directory)
  # As typed, or as found from the home directory.
  case $data in
    "" | "$before" | "$before/") ;;
    "~/"*) [ "$HOME/${data#??}" = "$before" ] || moved=1 ;;
    /*) moved=1 ;;
    *) [ "$HOME/$data" = "$before" ] || moved=1 ;;
  esac
  [ -z "${moved:-}" ] || fail "That server keeps its data in $before. To move \
it, uninstall the server, move the directory, and install it again with the new \
$(option DIR)."
  data=$before
  port=${port:-$(chosen "$1" port)}
  address=${address:-$(chosen "$1" address)}
  listen=${listen:-$(chosen "$1" listen)}
fi
data=${data:-mandua-server} port=${port:-8787} listen=${listen:-0.0.0.0}
data=$(absolute "$data")
case $data in
  *[,\"]*) fail "The directory name cannot have commas or quotes." ;;
esac
require_writable "$data"
if [ -z "$address" ]; then
  if [ -n "${SSH_CONNECTION:-}" ]; then
    address=$(echo "$SSH_CONNECTION" | cut -d' ' -f3)
  else
    address=$(ip -4 route get 192.0.2.1 2>/dev/null |
      sed -n 's/.* src \([0-9.]*\).*/\1/p')
  fi
  case $address in
    "" | 127.* | ::1) fail "Cannot tell the address other devices reach that \
computer at. Give it with $(option ADDRESS)" ;;
  esac
fi
# Taken by something other than the server being updated?
if [ "$port" != "$(chosen "$1" port)" ]; then
  used=$(printf ':%04X' "$port")
  if cat /proc/net/tcp /proc/net/tcp6 2>/dev/null |
    awk -v port="$used" '$4 == "0A" && substr($2, length($2) - 4) == port {
      found = 1 } END { exit !found }'; then
    fail "Port $port is in use there. Choose another with $(option PORT)"
  fi
fi
printf '%s\n' "$data" "$port" "$address" "$listen" "$state"
EOF
  data=$(sed -n 1p "$work/plan")
  port=$(sed -n 2p "$work/plan")
  address=$(sed -n 3p "$work/plan")
  listen=$(sed -n 4p "$work/plan")
  state=$(sed -n 5p "$work/plan")
  [ "$state" != new ] || confirm_here

  if [ -n "$target" ]; then
    echo "Copying the server to $place..."
    docker save "$image" | there docker load >/dev/null
  fi
  echo "Starting it..."
  script "$name" "$image" "$data" "$port" "$address" "$listen" <<'EOF'
mkdir -p -m 700 "$3"
before=
if installed "$1"; then
  before=$1-before
  docker stop "$1" >/dev/null
  docker rename "$1" "$before"
fi
running() {
  docker run -d --name "$1" --init --restart unless-stopped \
    --user "$(id -u):$(id -g)" --read-only --cap-drop ALL \
    --security-opt no-new-privileges --security-opt label=disable \
    --memory 512m --log-opt max-size=1m --log-opt max-file=2 \
    --mount "type=bind,source=$3,target=/data" -p "$6:$4:8787" \
    --label "mandua.directory=$3" --label "mandua.port=$4" \
    --label "mandua.address=$5" --label "mandua.listen=$6" \
    "$2" >/dev/null || return 1
  tries=50
  until docker logs "$1" 2>&1 | grep -q listening; do
    tries=$((tries - 1))
    [ "$tries" -gt 0 ] || return 1
    [ "$(docker container inspect -f '{{.RestartCount}}' "$1")" = 0 ] || return 1
    sleep 0.2
  done
}
if ! running "$@"; then
  echo "The server did not start:" >&2
  docker logs --tail 5 "$1" >&2 || true
  docker rm -f "$1" >/dev/null 2>&1 || true
  [ -n "$before" ] || exit 1
  docker rename "$before" "$1"
  docker start "$1" >/dev/null
  fail "The version installed before is running again."
fi
if [ -n "$before" ]; then
  old=$(docker container inspect -f '{{.Image}}' "$before")
  docker rm "$before" >/dev/null
  [ "$old" = "$(docker container inspect -f '{{.Image}}' "$1")" ] ||
    docker rmi "$old" >/dev/null 2>&1 || true
fi
EOF

  code=$(print_code)
  reached=
  if MANDUA_CODE=$code docker run --rm --network host -e MANDUA_CODE \
    --entrypoint mandua-server "$image" check 2>"$work/error"; then
    reached=1
  fi
  echo
  if [ "$state" = update ]; then
    echo "Updated the server on $place. Its notes are the same."
    [ -z "$reached" ] || echo "Your devices go on by themselves. If one needs something, it says so."
  else
    echo "The server is running on $place, and starts again after a reboot."
    echo "Its data is in $data there."
    echo
    echo "Connection code, for one device and for a day. Treat it like a password:"
    echo "  $code"
    echo
  fi
  if [ -z "$reached" ]; then
    cat "$work/error" >&2
    fail "The server runs, but this computer cannot reach it at $address. A \
firewall may block port $port there, or devices may need another address: run \
this again with $(sh -c "$(common); option ADDRESS")"
  fi
  [ "$state" = new ] || return 0
  echo "This computer reaches it."
  connect_here && return
  echo "On that device, open Mandu'a, choose Connect an Always-On Device and paste the code."
  echo "For another device: $(suggest server code)"
}

# Offers to connect the notes of this computer, which saves pasting the code.
connect_here() {
  [ -t 0 ] && [ -n "${CONNECT:-}" ] && [ -n "${NOTES:-}" ] || return 1
  if [ -z "$known" ]; then
    confirm "Connect the notes of this computer, in $NOTES, to it?" y || return 1
  elif [ "$known" = "$address" ]; then
    # It took the place of the one before, which these notes expect there.
    confirm "Connect the notes of this computer again, to this new one?" y || return 1
  else
    confirm "Connect the notes of this computer to it, instead of the one at $known?" n ||
      return 1
  fi
  MANDUA_CODE=$code sh -c "$CONNECT" || return 1
  echo
  echo "On other devices, open Mandu'a, choose Connect an Always-On Device and paste a new code."
  echo "To get one: $(suggest server code)"
}

back_up() {
  require_installed
  file=${FILE:-$HOME/mandua-backup-$(date +%Y%m%d-%H%M%S).sqlite}
  [ ! -e "$file" ] || fail "$file already exists; choose another name."
  umask 077
  script "$name" "$image" <<'EOF'
tool "$(chosen "$1" directory)" "$2" backup >/dev/null
EOF
  script "$name" >"$file.partial" <<'EOF' || { rm -f "$file.partial"; exit 1; }
cat "$(chosen "$1" directory)/backup.sqlite"
EOF
  mv "$file.partial" "$file"
  echo "Saved $file ($(du -h "$file" | cut -f1)). The notes in it are encrypted."
}

restore() {
  [ -n "${FILE:-}" ] || fail "Tell which copy to restore, with its file name."
  [ -f "$FILE" ] || fail "There is no file $FILE."
  require_installed
  directory=$(script "$name" <<'EOF'
chosen "$1" directory
EOF
  )
  incoming=$directory/.incoming.sqlite
  # Two lines, as the file cannot share the input with a script.
  there sh -c 'umask 077; cat >"$1"' sh "$incoming" <"$FILE"
  script "$name" "$image" "$directory" <<'EOF'
docker stop "$1" >/dev/null
result=0
tool "$3" "$2" restore /data/.incoming.sqlite >/dev/null || result=1
rm -f "$3/.incoming.sqlite"
docker start "$1" >/dev/null
[ "$result" = 0 ] || fail "Nothing was changed."
EOF
  echo "Restored. The data it replaced is beside it in $directory, on $place."
  echo "Synchronize the most up-to-date device first."
}

uninstall() {
  require_installed
  script "$name" "$image" <<'EOF'
directory=$(chosen "$1" directory)
docker rm -f "$1" >/dev/null
docker rmi "$2" >/dev/null 2>&1 || true
echo "Removed. The data is still in $directory there; delete it if you no \
longer need it."
EOF
}

case ${1:-} in
  install) install_server ;;
  code)
    require_installed
    print_code
    ;;
  backup) back_up ;;
  restore) restore ;;
  uninstall) uninstall ;;
  *) fail "Usage: server.sh install|code|backup|restore|uninstall" ;;
esac
