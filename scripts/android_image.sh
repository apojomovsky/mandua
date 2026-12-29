#!/bin/sh
# Builds the image of the Android app, with the diagram engine for phones that was compiled
# another time if nothing it is made from changed. Otherwise it compiles it, and keeps it.
# Usage: android_image.sh <development image> <image> <folder>
set -eu

base=$1
image=$2
folder=$3
# What the engine is made from: all but the tools that come after it.
made_from=$({
  sed '/^FROM .* AS engines$/,$d' docker/android.Dockerfile
  sed '/^FROM .* AS fonts$/,$d' docker/dev.Dockerfile
  cat engine/*
} | sha256sum | cut -c1-16)
kept=$folder/$made_from.tar
name=mandua-engine:$$
trap 'docker rmi "$name" >/dev/null 2>&1 || true' EXIT

build() {
  docker build -t "$image" --build-arg BASE="$base" "$@" - <docker/android.Dockerfile
}

if [ -f "$kept" ]; then
  docker import "$kept" "$name" >/dev/null
  build --build-arg ENGINE="$base" --build-arg ENGINES="$name"
  exit
fi
docker build --target diagrams -t "$name" -f docker/dev.Dockerfile engine
build --build-arg ENGINE="$name"
mkdir -p "$folder"
docker run --rm "$image" tar -c -C / --transform 's,^opt/merman-arm64-v8a,opt/android-merman/aarch64,' \
  --transform 's,^opt/merman-x86_64,opt/android-merman/x86_64,' \
  opt/merman-arm64-v8a/lib opt/merman-x86_64/lib >"$kept.new"
rm -f "$folder"/*.tar
mv "$kept.new" "$kept"
