#!/bin/sh
# Prints the container network a notes directory needs: none until sync is set up.
# Usage: network.sh <notes-directory>
set -eu

if [ -f "$1/.mandua/sync.sqlite" ]; then
  echo host
else
  echo none
fi
