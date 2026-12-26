#!/bin/sh
# Gathers what `make install` copies, inside the development container.
# Usage: stage.sh <build directory> <destination>
set -eu

build=$1
stage=$2
system=/usr/lib/x86_64-linux-gnu
rm -rf -- "$stage"
mkdir -p "$stage/lib" "$stage/fonts" "$stage/images" "$stage/scripts" "$stage/licences"

for program in mandua mandua-tui mandua-gui mandua-mcp mandua-server; do
  llvm-strip-22 -o "$stage/$program" "$build/$program"
done
llvm-strip-22 -o "$stage/lib/libmandua.so" "$build/libmandua.so"
# What a desktop with GTK may lack. The rest comes with GTK itself.
cp -L "$system/libjpeg.so.62" "$stage/lib/"
cp /opt/merman/lib/libmerman_ffi.so "$stage/lib/"
cp /opt/fonts/* "$stage/fonts/"
for package in fonts-inter fonts-jetbrains-mono libjpeg62-turbo; do
  cp "/usr/share/doc/$package/copyright" "$stage/licences/$package"
done
cp LICENSE "$stage/licences/mandua"
cp -R /opt/merman/licences "$stage/licences/merman"
cp -R /opt/wx/licences "$stage/licences/wxwidgets"
cp docker/server.Dockerfile "$stage/images/server.Dockerfile"
cp docker/agent.Dockerfile "$stage/images/agent.Dockerfile"
cp scripts/remote.sh scripts/server.sh scripts/agent.sh "$stage/scripts/"
cp assets/icon.svg "$stage/icon.svg"
