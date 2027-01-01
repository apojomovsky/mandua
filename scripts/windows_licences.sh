#!/bin/sh
# Gathers the licences of what the app for Windows contains, inside its image.
# Usage: windows_licences.sh <build directory> <destination>
set -eu

mkdir -p "$2"
cp LICENSE "$2/mandua.txt"
cp licences/lucide "$2/lucide.txt"
for package in fonts-inter fonts-jetbrains-mono; do
  cp "/usr/share/doc/$package/copyright" "$2/$package.txt"
done
# Those built into the program.
for package in "$1"/vcpkg_installed/x64-mingw-mandua/share/*/copyright; do
  name=${package%/copyright}
  name=${name##*/}
  case $name in catch2 | vcpkg-*) continue ;; esac
  cp "$package" "$2/$name.txt"
done
cp -R /opt/merman/licences "$2/merman"
cp -R /opt/reach/licences "$2/iroh"
cp -R /opt/wx/licences "$2/wxwidgets"
cp /opt/mingw/LICENSE.TXT "$2/llvm-mingw.txt"
