#!/bin/sh
# Shares out the tickets of GitHub, so that two people or agents never work on the same one.
# Usage: ticket.sh next | claims | claim <number> | release <number>
#
# A claim is the reference refs/claims/<number>. GitHub creates it only once, so of two that ask
# at the same time one gets it. The label and the comment are for whoever looks at the page.
set -eu

fail() {
  echo "$1" >&2
  exit 1
}

repo=${TICKET_REPO:-apojomovsky/mandua}
label=in-progress

claimed() { gh api "repos/$repo/git/matching-refs/claims/" --jq '.[].ref | sub("refs/claims/"; "")'; }

# Moves the tickets on the board, which is only to look at: without permission for it, the rest works.
board() {
  ${TICKET_BOARD:-python3 "$(dirname "$0")/board.py"} >/dev/null 2>&1 ||
    echo "The board was not changed. It needs: gh auth refresh -h github.com -s project" >&2
}

# Those open: number, blockers still open, labels between commas, milestone, title.
open_tickets() {
  gh api --paginate "repos/$repo/issues?state=open&per_page=100" --jq '.[]
    | select(.pull_request == null)
    | [.number, (.issue_dependencies_summary.blocked_by // 0), ([.labels[].name] | join(",")),
      (.milestone.title // "-"), .title]
    | @tsv'
}

number() {
  case ${1:-} in '' | *[!0-9]*) fail "Say the number of the ticket." ;; esac
  echo "$1"
}

case ${1:-} in
  next)
    taken=" $(claimed | tr '\n' ' ') "
    tickets=$(open_tickets)
    # By release, those without one at the end.
    releases=$(printf '%s\n' "$tickets" | cut -f4 | cut -d' ' -f1 | grep '^[0-9]' | sort -uV || true)
    for release in $releases -; do
      for priority in high normal low; do
        printf '%s\n' "$tickets" | while IFS="$(printf '\t')" read -r id blockers labels milestone title; do
          [ "${milestone%% *}" = "$release" ] || continue
          case ",$labels," in *,needs-decision,*) continue ;; *",priority:$priority,"*) ;; *) continue ;; esac
          case $taken in *" $id "*) continue ;; esac
          [ "$blockers" = 0 ] || continue
          echo "#$id $release $priority: $title"
        done
      done
    done
    ;;
  claims)
    claimed | while read -r id; do
      gh api "repos/$repo/issues/$id" --jq '"#\(.number) \(.state): \(.title)"'
      gh api "repos/$repo/issues/$id/comments" \
        --jq 'map(select(.body | startswith("Claimed for"))) | last | "  \(.created_at) \(.body)"'
    done
    ;;
  claim)
    id=$(number "${2:-}")
    branch=$(git symbolic-ref --quiet --short HEAD) || fail "Make the branch of the ticket first."
    case $branch in
      */"$id"-*) ;;
      *) fail "The branch has to be named after the ticket, as in feat/$id-short-name. This is $branch." ;;
    esac
    # Read before claiming, so that nothing is left behind if it cannot be taken.
    ticket=$(gh api "repos/$repo/issues/$id" \
      --jq '[.state, (.issue_dependencies_summary.blocked_by // 0), ([.labels[].name] | join(","))] | @tsv')
    IFS="$(printf '\t')" read -r state blockers labels <<END
$ticket
END
    [ "$state" = open ] || fail "#$id is closed."
    [ "$blockers" = 0 ] || fail "#$id waits for another ticket, which its page names."
    case ",$labels," in *,needs-decision,*) fail "#$id waits for an answer from the maintainer." ;; esac
    commit=$(gh api "repos/$repo/commits/master" --jq .sha)
    if ! answer=$(gh api -X POST "repos/$repo/git/refs" -f "ref=refs/claims/$id" -f "sha=$commit" 2>&1); then
      case $answer in
        *"already exists"*) fail "#$id is taken. Choose another one: ticket.sh next" ;;
        *) fail "#$id could not be claimed: $answer" ;;
      esac
    fi
    gh api -X POST "repos/$repo/issues/$id/labels" -f "labels[]=$label" --silent
    gh api -X POST "repos/$repo/issues/$id/comments" -f "body=Claimed for the branch \`$branch\`." --silent
    board
    echo "#$id is yours, for $branch."
    ;;
  release)
    id=$(number "${2:-}")
    gh api -X DELETE "repos/$repo/git/refs/claims/$id" --silent
    gh api -X DELETE "repos/$repo/issues/$id/labels/$label" --silent 2>/dev/null || true
    board
    echo "#$id can be taken by anybody."
    ;;
  *) fail "Usage: ticket.sh next | claims | claim <number> | release <number>" ;;
esac
