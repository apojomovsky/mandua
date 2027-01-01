#!/bin/sh
# Prints the image that has the diagram engine, and what reaches other networks, compiled
# for phones or for Windows. It is named after what they are made from, so it is compiled only if that changed, which
# takes long. All the working trees of a computer share it.
# Usage: engine_image.sh android|windows <development image> [folder]
# A folder keeps it as a file too, for computers that forget their images.
set -eu

for=$1
base=$2
folder=${3:-}
recipe=docker/$for.Dockerfile
# All but the tools that come after it, and the day of the packages, which only help to
# compile it.
made_from=$({
  sed '/^FROM .* AS engines$/,$d' "$recipe"
  sed '/^FROM .* AS fonts$/,$d' docker/dev.Dockerfile
  find engine -type f | LC_ALL=C sort | xargs cat
} | sed 's,/[0-9]*T000000Z,,' | sha256sum | cut -c1-16)
image=mandua-engine:$for-$made_from

# Whether the file in the folder is of this engine.
is_kept() {
  [ "$(cat "$folder/$for.made-from" 2>/dev/null)" = "$made_from" ]
}

if ! docker image inspect "$image" >/dev/null 2>&1; then
  if [ -n "$folder" ] && is_kept; then
    docker import "$folder/$for.tar" "$image" >/dev/null
  else
    docker build --target diagrams -t mandua-engine:source -f docker/dev.Dockerfile engine >&2
    docker build --target compiled -t "$image" --build-arg BASE="$base" \
      --build-arg ENGINE=mandua-engine:source - <"$recipe" >&2
  fi
fi
if [ -n "$folder" ] && ! is_kept; then
  mkdir -p "$folder"
  # The name last: without it, the file does not count.
  printf 'FROM %s\n' "$image" | docker build --output "type=tar,dest=$folder/$for.tar" - >&2
  echo "$made_from" >"$folder/$for.made-from"
fi
echo "$image"
