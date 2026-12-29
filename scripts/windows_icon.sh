#!/bin/sh
# Makes an icon of Windows, with the sizes that it uses, from a drawing.
# Usage: windows_icon.sh <drawing.svg> <icon.ico>
set -eu

work=$(mktemp -d)
trap 'rm -r -- "$work"' EXIT
for size in 16 20 24 32 40 48 64 256; do
  rsvg-convert -w $size -h $size "$1" -o "$work/$(printf %03d $size).png"
done
convert "$work"/*.png "$2"
