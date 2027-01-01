#!/bin/sh
# Gathers the licences of all that goes in the library, in one file, and refuses those
# that are not permissive. Runs in engine/reach once it was compiled.
# Usage: licences.sh <file> <empty folder to work in>
set -eu

out=$1
work=$2
sources=$(echo "${CARGO_HOME:-$HOME/.cargo}"/registry/src/*)
cargo tree --locked --prefix none --edges normal --format '{p}|{l}' \
  --target x86_64-unknown-linux-gnu --target x86_64-pc-windows-gnullvm \
  --target aarch64-linux-android --target x86_64-linux-android |
  grep -vE '^(mandua-reach .*)?$' | sed 's/ (\*)$//; s/ (proc-macro)//' | sort -u >"$work/list"
# One of the choices that each offers has to be among these.
bad=$(grep -vE '\|.*(MIT|Apache-2\.0|BSD-[23]-Clause|ISC|Zlib|Unlicense|CC0-1\.0|0BSD|BSL-1\.0|Unicode-3\.0|CDLA-Permissive-2\.0)' "$work/list" || true)
[ -z "$bad" ] || { echo "Not permissive: $bad" >&2; exit 1; }
# Many have the same text, which is written once.
mkdir "$work/texts"
while IFS='|' read -r package licence; do
  name=${package% v*}
  version=${package##* v}
  find "$sources/$name-$version" -maxdepth 1 -type f \
    \( -iname 'licen[sc]e*' -o -iname 'copying*' -o -iname 'notice*' \) | sort |
    while read -r file; do
      text=$(tr -s ' \t\r\n' ' ' <"$file" | sha256sum | cut -c1-16)
      [ -f "$work/texts/$text" ] || cp "$file" "$work/texts/$text"
      echo "$name $version ($licence)" >>"$work/texts/$text.of"
    done
done <"$work/list"
{
  echo "What reaches your always-on device from another network has these parts:"
  echo
  sed 's/|/ (/; s/$/)/' "$work/list"
  for of in "$work"/texts/*.of; do
    printf '\n==== The licence of:\n\n'
    sort -u "$of"
    printf '\n'
    cat "${of%.of}"
  done
} >"$out"
echo "$(wc -l <"$work/list") packages"
