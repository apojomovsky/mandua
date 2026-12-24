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
for library in wx_gtk3u_html-3.2.so.0 wx_gtk3u_aui-3.2.so.0 wx_gtk3u_stc-3.2.so.0 \
  wx_gtk3u_core-3.2.so.0 wx_baseu-3.2.so.0 jpeg.so.62; do
  cp -L "$system/lib$library" "$stage/lib/"
done
cp /opt/merman/lib/libmerman_ffi.so "$stage/lib/"
for style in Regular Italic Bold BoldItalic; do
  cp "/usr/share/fonts/opentype/inter/Inter-$style.otf" \
    "/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-$style.ttf" "$stage/fonts/"
done
for package in fonts-inter fonts-jetbrains-mono libwxbase3.2-1t64 libjpeg62-turbo; do
  cp "/usr/share/doc/$package/copyright" "$stage/licences/$package"
done
cp LICENSE "$stage/licences/mandua"
cp -R /opt/merman/licences "$stage/licences/merman"
cp deploy/Dockerfile "$stage/images/server.Dockerfile"
cp deploy/agent.Dockerfile "$stage/images/agent.Dockerfile"
cp scripts/remote.sh scripts/server.sh scripts/agent.sh "$stage/scripts/"
cp assets/icon.svg "$stage/icon.svg"
