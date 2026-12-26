#!/bin/sh
# Names the images of a kind that no working tree of this repository uses.
# Usage: old_images.sh <repository of images>
set -eu

used=$(git worktree list --porcelain | sed -n 's/^worktree //p' | while read -r tree; do
  # Trees of before this script only know the first one.
  MAKEFLAGS='' make -s -C "$tree" print-images 2>/dev/null ||
    MAKEFLAGS='' make -s -C "$tree" print-image 2>/dev/null || true
done)
[ -n "$used" ] || exit 0
docker images "$1" --format '{{.Repository}}:{{.Tag}}' | grep -vxF "$used" || true
