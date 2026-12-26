#!/bin/sh
# Puts the files of a release on GitHub, for everybody. Usage: publish.sh <version>
set -eu

version=$1
files=.build/release
fail() {
  echo "$1" >&2
  exit 1
}

commit=$(git rev-parse HEAD)
[ -z "$(git status --porcelain)" ] || fail "There are changes that are not committed."
[ "$(cat "$files/commit" 2>/dev/null)" = "$commit" ] ||
  fail "The files are not of this commit: make release"
[ "$(cat "$files/tested" 2>/dev/null)" = "$commit" ] ||
  fail "The files were not tested: make release-test"
(cd "$files" && sha256sum --quiet -c SHA256SUMS) || fail "The files changed after building them."
notes=$(awk -v title="## $version" '
  $0 == title { on = 1; next }
  /^## / { on = 0 }
  on' CHANGELOG.md)
[ -n "$notes" ] || fail "CHANGELOG.md says nothing about $version."
git fetch -q origin
git merge-base --is-ancestor "$commit" origin/master ||
  fail "This commit is not on GitHub yet: git push origin master"
if gh release view "v$version" >/dev/null 2>&1; then fail "$version was published already."; fi

printf '%s\n\n' "$notes"
(cd "$files" && ls -lh mandua-* SHA256SUMS)
printf '\nPublish %s for everybody? [y/N] ' "$version"
read -r answer
[ "$answer" = y ] || fail "Nothing was published."
printf '%s\n' "$notes" | gh release create "v$version" --target "$commit" \
  --title "Mandu'a $version" --notes-file - "$files"/mandua-* "$files/SHA256SUMS"
