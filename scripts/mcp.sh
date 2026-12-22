#!/bin/sh
# Starts the MCP server for a client. Standard output carries only the protocol.
# Usage: scripts/mcp.sh [notes-directory]
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
notes=${1:-$HOME/mandua-notes}
image=mandua-dev:$(sha256sum "$root/Dockerfile" | cut -c1-16)
if [ ! -x "$root/.build/mandua-mcp" ] ||
  ! docker image inspect "$image" >/dev/null 2>&1; then
  echo "mandua: run 'make build' in $root first" >&2
  exit 1
fi
mkdir -p "$notes"
notes=$(cd "$notes" && pwd)
network=$(sh "$root/scripts/network.sh" "$notes")
exec docker run --rm -i --init --network "$network" --user "$(id -u):$(id -g)" \
  -v "$root/.build:/app:ro" -v "$notes:/notes" "$image" /app/mandua-mcp /notes
