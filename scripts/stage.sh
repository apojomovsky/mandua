#!/bin/sh
# Gathers what `make install` copies, inside the development container.
# Usage: stage.sh <build directory> <destination>
set -eu

build=$1
stage=$2
system=/usr/lib/x86_64-linux-gnu
rm -rf -- "$stage"
mkdir -p "$stage/lib" "$stage/fonts" "$stage/images" "$stage/scripts" "$stage/licences"

for program in mandua mandua-tui mandua-gui mandua-pdf mandua-mcp mandua-server mandua-remind; do
  llvm-strip-22 -o "$stage/$program" "$build/$program"
  # Libraries are only looked for beside it, and not where they are in this image.
  printf 'file(RPATH_SET FILE "%s" NEW_RPATH "$ORIGIN/lib")\n' "$stage/$program" >"$stage/rpath"
  cmake -P "$stage/rpath"
done
rm "$stage/rpath"
for name in libmandua.so libmandua_diagram.so; do
  llvm-strip-22 -o "$stage/lib/$name" "$build/$name"
done
# What a desktop with GTK may lack. The rest comes with GTK itself.
for library in libjpeg.so.62 libSM.so.6 libICE.so.6; do
  cp -L "$system/$library" "$stage/lib/"
done
cp /opt/merman/lib/libmerman_ffi.so /opt/reach/lib/libmandua_reach.so "$stage/lib/"
cp /opt/fonts/* "$stage/fonts/"
for package in fonts-inter fonts-jetbrains-mono libjpeg62-turbo libsm6 libice6; do
  cp "/usr/share/doc/$package/copyright" "$stage/licences/$package"
done
cp LICENSE "$stage/licences/mandua"
cp licences/lucide "$stage/licences/lucide"
# Those built into the programs.
for package in "$build"/vcpkg_installed/x64-linux/share/*/copyright; do
  name=${package%/copyright}
  name=${name##*/}
  case $name in catch2 | vcpkg-*) continue ;; esac
  cp "$package" "$stage/licences/$name"
done
cp -R /opt/merman/licences "$stage/licences/merman"
cp -R /opt/reach/licences "$stage/licences/iroh"
cp -R /opt/wx/licences "$stage/licences/wxwidgets"
cp docker/server.Dockerfile "$stage/images/server.Dockerfile"
cp docker/agent.Dockerfile "$stage/images/agent.Dockerfile"
cp scripts/remote.sh scripts/server.sh scripts/agent.sh "$stage/scripts/"
cp scripts/install.sh "$stage/install.sh"
cp assets/icon.svg "$stage/icon.svg"
chmod 755 "$stage"/scripts/*.sh "$stage/install.sh"
chmod 644 "$stage"/lib/*
