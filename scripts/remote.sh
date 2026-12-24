#!/bin/sh
# Runs things on another computer through SSH, or on this one. Meant to be
# sourced, with TARGET=[user@host] set. Scripts can use what `common` prints.

target=${TARGET:-}
place=${target:-this computer}
work=$(mktemp -d)

cleanup() {
  [ -z "$target" ] || ssh -o ControlPath="$work/ssh" -O exit "$target" \
    2>/dev/null || true
  rm -rf -- "$work"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

fail() {
  echo "$1" >&2
  exit 1
}

# How the user runs a command of ours on that computer: `suggest server code`.
suggest() {
  if [ -n "${MANDUA_COMMAND:-}" ]; then
    echo "mandua $1 $2${target:+ $target}"
  else
    echo "make $1-$2${target:+ HOST=$target}"
  fi
}

# Asks, in a terminal only: `confirm <question> <y or n, the default>`. Otherwise
# only --yes is a yes.
confirm() {
  if [ -n "${YES:-}" ]; then return 0; fi
  [ -t 0 ] || return 1
  if [ "$2" = y ]; then printf '%s [Y/n] ' "$1"; else printf '%s [y/N] ' "$1"; fi
  read -r answer || return 1
  case ${answer:-$2} in [yY]*) return 0 ;; *) return 1 ;; esac
}

# Builds an image from an installed program; make builds its own.
prepare() {
  here=$(cd "$(dirname "$0")/.." && pwd)
  [ -f "$here/images/$1.Dockerfile" ] || return 0
  command -v docker >/dev/null 2>&1 && docker info >/dev/null 2>&1 ||
    fail "Docker is needed on this computer too, to send programs to another."
  echo "Preparing the program..."
  before=$(docker image inspect -f '{{.Id}}' "$image" 2>/dev/null || true)
  docker build -q -t "$image" -f "$here/images/$1.Dockerfile" "$here" >/dev/null
  [ -z "$before" ] ||
    [ "$(docker image inspect -f '{{len .RepoTags}}' "$before" 2>/dev/null)" != 0 ] ||
    docker rmi "$before" >/dev/null 2>&1 || true
}

quote() {
  printf "'%s' " "$(printf '%s' "$1" | sed "s/'/'\\\\''/g")"
}

# Runs a command there. One connection is shared, so a password is asked once.
# With terminal=1, the command can ask the user, if there is one.
there() {
  if [ -z "$target" ]; then
    "$@"
    return
  fi
  line=
  for word in "$@"; do line="$line$(quote "$word")"; done
  if [ -n "${terminal:-}" ] && [ -t 0 ]; then set -- -t; else set --; fi
  ssh "$@" -C -o ControlMaster=auto -o ControlPath="$work/ssh" \
    -o ControlPersist=60 "$target" "$line"
}

# Runs a script given as input there, with functions they share.
script() {
  { common; own; cat; } | there sh -s -- "$@"
}

# Functions of one program only; it may replace this.
own() { :; }

common() {
  echo "installed_program='${MANDUA_COMMAND:+1}'"
  cat <<'EOF'
set -eu
# The name of an option, as the user gives it: `option PORT`.
option() {
  if [ -n "$installed_program" ]; then
    echo "--$(echo "$1" | tr 'A-Z_' 'a-z-')"
  else
    echo "$1="
  fi
}
fail() {
  echo "$1" >&2
  exit 1
}
require_docker() {
  command -v docker >/dev/null 2>&1 ||
    fail "Docker is not installed there: https://docs.docker.com/engine/install"
  docker info >/dev/null 2>&1 || fail "Docker does not answer there. Is it \
running, and may your user run it without sudo (sudo usermod -aG docker \
\$USER, then log in again)?"
}
# Whether our programs, called $1, can run there.
require_platform() {
  [ "$(uname -m)" = x86_64 ] ||
    fail "$1 only runs on x86_64 for now, and that computer is $(uname -m)."
  case $(docker info -f '{{.SecurityOptions}}') in
    *rootless*) fail "Docker runs rootless there, which is not supported yet." ;;
  esac
}
# A directory as typed, from the home directory unless it is absolute.
absolute() {
  case $1 in
    "~") echo "$HOME" ;;
    "~/"*) echo "$HOME/${1#??}" ;;
    /*) echo "$1" ;;
    *) echo "$HOME/$1" ;;
  esac
}
require_writable() {
  near=$1
  while [ ! -e "$near" ]; do near=$(dirname "$near"); done
  if [ ! -d "$near" ] || [ ! -w "$near" ]; then
    fail "You cannot write to $near there. Choose another with $(option DIR), or make it yours \
first: sudo install -d -o $(id -un) $1"
  fi
}
EOF
}
