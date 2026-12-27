#!/bin/sh
# Keeps personal details and secrets out of the repository, which anyone can read.
# Usage: privacy.sh files            what git tracks, as it is now
#        privacy.sh commit           what is about to be committed, and by whom
#        privacy.sh message <file>   the message of a commit
#        privacy.sh push             commits about to be sent, as git tells a pre-push hook
# Examples use example.org, /home/ana, and the addresses kept for documentation, 192.0.2.x.
set -eu

email='[A-Za-z0-9._%+-]+@[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,}'
home='/(home|Users)/[A-Za-z0-9_][A-Za-z0-9._-]*'
byte='[0-9]{1,3}'
network="(192\.168|172\.(1[6-9]|2[0-9]|3[01])|10\.$byte|100\.(6[4-9]|[7-9][0-9]|1[01][0-9]|12[0-7]))\.$byte\.$byte"
tailnet='[A-Za-z0-9-]+\.ts\.net'
key='-----BEGIN [A-Z ]*PRIVATE KEY'
token='(gh[pousr]_|github_pat_|sk-ant-|xox[abpr]-|AKIA)[A-Za-z0-9_-]{16,}'
code='mandua://[^ /"]+/#[A-Za-z0-9_-]{40,}'
personal="$email|$home|$network|$tailnet|$key|$token|$code"

# People and places that do not exist, and the computer as an emulated phone sees it.
invented='[A-Za-z0-9._%+-]+@(users\.noreply\.github\.com|([a-z0-9-]+\.)*example\.(org|com|net))'
invented="$invented|/home/(ana|anabel|me|some|user|mandua|mandua-notes)|10\.0\.2\.2|[A-Za-z0-9._-]+@[0-9]x\.[a-z]+"

# Reads "place:match" lines, and prints those that are about somebody.
not_invented() {
  grep -vE "(^|:)($invented)\$" || true
}

refuse() {
  [ -n "$1" ] || return 0
  printf '%s\n' "$1" | sort -u | head -20 >&2
  echo "Refused: $2 Everybody can read this repository; see docs/development.md." >&2
  exit 1
}

check_emails() {
  others=$(sort -u | grep -vE '^[^@]+@users\.noreply\.github\.com$' || true)
  refuse "$others" "commits need the no-reply address of GitHub, not this one."
}

case ${1:-} in
  files)
    refuse "$(git grep -nIoE -e "$personal" | not_invented)" "this looks personal or secret."
    ;;
  commit)
    for who in GIT_AUTHOR_IDENT GIT_COMMITTER_IDENT; do
      git var $who | sed 's/.*<\(.*\)>.*/\1/'
    done | check_emails
    refuse "$(git grep --cached -nIoE -e "$personal" | not_invented)" \
      "this looks personal or secret."
    ;;
  message)
    refuse "$(grep -oE -e "$personal" "$2" | not_invented)" "the message looks personal or secret."
    ;;
  push)
    while read -r _ new _ old; do
      # Nothing is sent when a branch is deleted.
      case $new in *[!0]*) ;; *) continue ;; esac
      set -- "$new" --not --remotes
      case $old in
        *[!0]*) if git cat-file -e "$old" 2>/dev/null; then set -- "$@" "$old"; fi ;;
      esac
      git log --format='%ae%n%ce' "$@" | check_emails
      found=$(git log -p -m -U0 --no-color --no-ext-diff --format='+%B' "$@" | grep '^+' |
        grep -oE -e "$personal" | not_invented)
      refuse "$found" "a commit has this, even if a later one removed it."
    done
    ;;
  *)
    sed -n '2,7s/^# //p' "$0" >&2
    exit 2
    ;;
esac
