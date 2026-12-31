#!/bin/sh
# Tests when scripts/engine_image.sh compiles the diagram engine, with a stand-in for Docker
# that keeps the names of its images in a file.
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -r "$work"' EXIT
mkdir "$work/bin" "$work/tree"
cp -R "$root/docker" "$root/engine" "$root/scripts" "$work/tree/"
touch "$work/images"
cat >"$work/bin/docker" <<'END'
#!/bin/sh
case "$1 $2" in
  'image inspect') grep -qxF "$3" "$IMAGES" ;;
  'build --target')
    echo compiled >>"$CALLS"
    echo "$5" >>"$IMAGES" ;;
  'build --output')
    printf engine >"${3#type=tar,dest=}" ;;
  import*)
    echo imported >>"$CALLS"
    echo "$3" >>"$IMAGES" ;;
esac
END
chmod +x "$work/bin/docker"
export IMAGES="$work/images" CALLS="$work/calls" PATH="$work/bin:$PATH"
cd "$work/tree"

# Checks how many times it was compiled, or taken from a file, since the last time.
does() {
  what=$1
  shift
  : >"$CALLS"
  sh scripts/engine_image.sh "$@" >"$work/name"
  if [ "$(sort -u "$CALLS")" != "$what" ]; then
    echo "engine image test: '$*' did '$(sort -u "$CALLS")' instead of '$what'" >&2
    exit 1
  fi
}

does compiled android base folder
does '' android base folder
does compiled windows base
does '' windows other-base
# Packages of the other programs, and the day of all of them.
sed -i 's/[0-9]*T000000Z/20300101T000000Z/; s/^FROM .* AS fonts$/&\nRUN true/' docker/dev.Dockerfile
does '' android base folder
does '' windows base
# A computer that forgot its images.
: >"$IMAGES"
does imported android base folder
echo '// more' >>engine/mandua_pdf.rs
does compiled android base folder
does compiled windows base
: >"$IMAGES"
does imported android base folder
echo 'engine image test passed'
