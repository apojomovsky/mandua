#!/bin/sh
# Adds mandua_pdf.rs to the library of the diagram engine, inside the image that builds it.
# Usage: add.sh <source of the engine> <folder of this file>
set -eu

ffi=$1/crates/merman-ffi
cp "$2/mandua_pdf.rs" "$ffi/src/"
cp "$2/mandua_pdf.h" "$ffi/include/"
echo 'mod mandua_pdf;' >>"$ffi/src/lib.rs"
# Parts that the engine has already, in the same versions, and nothing else.
sed -i '/^\[dependencies\]$/a\
harfrust = "0.15.0"\
krilla = { workspace = true, features = ["raster-images"] }\
krilla-svg.workspace = true\
skrifa = "0.42.0"\
unicode-bidi = "0.3.18"\
unicode-segmentation = "1.14.0"\
usvg.workspace = true' "$ffi/Cargo.toml"
cd "$1"
cp Cargo.lock Cargo.lock.before
cargo update --workspace --quiet
# Only the list of what the library uses can have changed.
versions() { grep -E '^(name|version) = ' "$1"; }
versions Cargo.lock.before >before.txt
versions Cargo.lock >after.txt
cmp before.txt after.txt
rm Cargo.lock.before before.txt after.txt
