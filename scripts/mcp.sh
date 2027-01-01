#!/bin/sh
# Starts the MCP server for a client. Standard output carries only the protocol.
# Usage: scripts/mcp.sh [notes-directory [--read-only]]
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
notes=${1:-$HOME/mandua-notes}
[ $# -eq 0 ] || shift
image=mandua-dev:$(cd "$root" && cat docker/dev.Dockerfile $(find engine -type f | LC_ALL=C sort) |
  sha256sum | cut -c1-16)
if [ ! -x "$root/.build/mandua-mcp" ] ||
  ! docker image inspect "$image" >/dev/null 2>&1; then
  echo "mandua: run 'make build' in $root first" >&2
  exit 1
fi
mkdir -p "$notes"
notes=$(cd "$notes" && pwd)
state=${XDG_STATE_HOME:-$HOME/.local/state}/mandua
mkdir -p "$state"
network=$(sh "$root/scripts/network.sh" "$notes")
exec docker run --rm -i --init --log-driver none --network "$network" --hostname "$(uname -n)" --user "$(id -u):$(id -g)" \
  -v "$root/.build:/app:ro" -v "$notes:/notes" \
  -e XDG_STATE_HOME=/state \
  -v "$state:/state/mandua" \
  -e MANDUA_HOST_NOTES="$notes" -e MANDUA_HOST_HOME="$HOME" "$image" /app/mandua-mcp /notes "$@"
