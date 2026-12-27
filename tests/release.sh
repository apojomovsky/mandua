#!/bin/sh
# Tries the files of a release where people would use them.
# Usage: release.sh <version> <image with a screen> <image of Android>
set -eu

version=$1
dev=$2
android=$3
files=$PWD/.build/release
mkdir -p "$PWD/.build/screenshots/release"
shots=$PWD/.build/screenshots/release
work=$(mktemp -d "$PWD/.build/release test-XXXXXX")
name=mandua-release-test-$$

cleanup() {
  docker rm -f "$name-screen" "$name-ubuntu" "$name-debian" "$name-fedora" "$name-arch" "$name-package-ubuntu" \
    >/dev/null 2>&1 || true
  rm -rf -- "$work"
}
trap cleanup EXIT
trap 'exit 130' INT TERM
fail() {
  echo "release test: $1" >&2
  exit 1
}

(cd "$files" && sha256sum --quiet -c SHA256SUMS) || fail "wrong checksums"
docker run --rm -v "$files:/files:ro" "$android" sh -c '
  "$(ls -d /opt/android/build-tools/*/ | tail -n 1)aapt2" dump badging /files/mandua-android-arm64.apk &&
  "$(ls -d /opt/android/build-tools/*/ | tail -n 1)apksigner" verify /files/mandua-android-arm64.apk' \
  >"$work/apk" 2>&1 || { cat "$work/apk" >&2; fail "the Android app"; }
grep -q "^package: name='io.github.apojomovsky.mandua' .*versionName='$version'" "$work/apk" ||
  fail "the Android app has another name or version"
grep -q "native-code: 'arm64-v8a'" "$work/apk" || fail "the Android app is for another processor"

mkdir "$work/x11"
chmod 1777 "$work/x11"
docker run -d --rm --init -u "$(id -u):$(id -g)" --name "$name-screen" -v "$work/x11:/tmp/.X11-unix" \
  -v "$shots:/shots" "$dev" sh -c '
  for n in 1 2 3 4; do Xvfb :$n -screen 0 1300x820x24 >/dev/null 2>&1 & done; wait' >/dev/null

# What is the same everywhere; $1 is how to call the program.
cat >"$work/use.sh" <<'END'
set -eu
fail() { echo "$1" >&2; exit 1; }
as_user() { setpriv --reuid 1000 --regid 1000 --clear-groups env HOME=/tmp/home "$@"; }
use() {
  as_user "$@" version | grep -q "^Mandu'a $VERSION (" || fail "$1 has another version"
  echo "# From $1" | as_user "$@" /tmp/home/mandua-notes put first
  as_user "$@" /tmp/home/mandua-notes search from | grep -qx first || fail "$1 does not find"
  printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}' \
    '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"read_note","arguments":{"id":"first"}}}' |
    as_user "$@" mcp | grep -q "# From" || fail "$1 does not serve agents"
}
libraries() {
  for file in "$1"/mandua*; do
    if ldd "$file" | grep "not found"; then fail "$file lacks libraries"; fi
  done
}
# window <picture> <program>...: opens the desktop app and leaves time for a picture.
window() {
  picture=$1
  shift
  as_user DISPLAY=$DISPLAY "$@" >/tmp/window.log 2>&1 &
  app=$!
  sleep 5
  kill -0 "$app" 2>/dev/null || { cat /tmp/window.log >&2; fail "$picture: no desktop app"; }
  touch "/shared/$picture.ready"
  tries=100
  until [ -f "/shared/$picture.done" ]; do
    tries=$((tries - 1))
    [ "$tries" -gt 0 ] || fail "$picture: no picture"
    sleep 0.1
  done
  kill "$app"
  wait "$app" || true
}
mkdir -p /tmp/home
chown 1000:1000 /tmp/home
END

cat >"$work/package.sh" <<'END'
. /shared/use.sh
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends /files/mandua-linux-amd64.deb
use mandua
libraries /usr/lib/mandua
grep -q '^Exec=/usr/lib/mandua/mandua-gui$' /usr/share/applications/mandua.desktop
window "$DISTRO-package" /usr/lib/mandua/mandua-gui
apt-get remove -y -qq mandua
[ ! -e /usr/lib/mandua ] && [ ! -e /usr/bin/mandua ] || fail "something is left"
[ -f /tmp/home/mandua-notes/first.md ] || fail "the notes are gone"
END

cat >"$work/files.sh" <<'END'
. /shared/use.sh
case $DISTRO in
  fedora) dnf install -y -q gtk3 tar gzip util-linux ;;
  arch) pacman -Syu --noconfirm --quiet gtk3 ;;
  *)
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends libgtk-3-0t64
    ;;
esac
cd /tmp/home
as_user tar xzf /files/mandua-linux-x86_64.tar.gz
use /tmp/home/mandua/mandua
as_user /tmp/home/mandua/install.sh >/tmp/log
rm -r /tmp/home/mandua
use /tmp/home/.local/bin/mandua
libraries /tmp/home/.local/lib/mandua
window "$DISTRO-archive" /tmp/home/.local/lib/mandua/mandua-gui
as_user /tmp/home/.local/lib/mandua/install.sh uninstall >/tmp/log
[ ! -e /tmp/home/.local/lib/mandua ] && [ ! -e /tmp/home/.local/bin/mandua ] ||
  fail "something is left"
# Containers cannot mount it, so here it unpacks itself; a computer mounts it.
export APPIMAGE_EXTRACT_AND_RUN=1
use /files/mandua-linux-x86_64.AppImage
window "$DISTRO-appimage" /files/mandua-linux-x86_64.AppImage
END

# try <distribution> <image> <script> <screen>
try() {
  docker run --rm --init --name "$name-$1" -e DISTRO="$1" -e VERSION="$version" \
    -e DISPLAY=":$4" -v "$work/x11:/tmp/.X11-unix" -v "$files:/files:ro" -v "$work:/shared" \
    "$2" sh "/shared/$3" >"$work/$1.log" 2>&1 && touch "$work/$1.passed" ||
    { echo "release test: $1" >&2; tail -n 25 "$work/$1.log" >&2; }
  touch "$work/$1.over"
}
# Two at a time, as they mostly wait for downloads.
(try ubuntu ubuntu:24.04 files.sh 1; try debian debian:trixie-slim package.sh 2) &
(try fedora fedora:latest files.sh 3; try arch archlinux:latest files.sh 4) &
while [ ! -f "$work/debian.over" ] || [ ! -f "$work/arch.over" ]; do
  for ready in "$work"/*.ready; do
    [ -f "$ready" ] || continue
    picture=$(basename "$ready" .ready)
    case $picture in ubuntu*) n=1 ;; debian*) n=2 ;; fedora*) n=3 ;; *) n=4 ;; esac
    docker exec "$name-screen" import -display ":$n" -window root "/shots/$picture.png"
    rm -f "$ready"
    touch "$work/$picture.done"
  done
  sleep 0.2
done
wait
for distro in ubuntu debian fedora arch; do
  [ -f "$work/$distro.passed" ] || fail "$distro"
  echo "  passed: $distro"
done

# The package on Ubuntu too, whose libraries have other names.
try package-ubuntu ubuntu:24.04 package.sh 1 &
until [ -f "$work/package-ubuntu.over" ]; do
  if [ -f "$work/package-ubuntu-package.ready" ]; then
    docker exec "$name-screen" import -display :1 -window root /shots/ubuntu-package.png
    rm "$work/package-ubuntu-package.ready"
    touch "$work/package-ubuntu-package.done"
  fi
  sleep 0.2
done
wait
[ -f "$work/package-ubuntu.passed" ] || fail "the package on Ubuntu"
echo "  passed: package on ubuntu"

# On this computer the AppImage is mounted, as for people. An agent has to be given its own
# path, not the one where it is mounted now.
image="$work/my apps/mandua.AppImage"
mkdir -p "$work/my apps" "$work/home/mandua-notes" "$work/bin"
cp "$files/mandua-linux-x86_64.AppImage" "$image"
printf '#!/bin/sh\n[ "$1 $2" != "mcp get" ] || exit 1\necho "$@" >>"%s/claude.log"\n' "$work" \
  >"$work/bin/claude"
chmod 755 "$work/bin/claude"
here() { env -u XDG_CONFIG_HOME -u XDG_STATE_HOME HOME="$work/home" PATH="$work/bin:/usr/bin:/bin" "$@"; }
here "$image" version | grep -q "^Mandu'a $version (" || fail "the AppImage does not run here"
here "$image" agent install --yes </dev/null >"$work/agent.log" 2>&1 || {
  cat "$work/agent.log" >&2
  fail "no agent from the AppImage"
}
grep -qF "$image" "$work/claude.log" || { cat "$work/claude.log" >&2; fail "the agent gets a passing path"; }
# So do the reminders, on a bus of their own and not on the desktop of who runs this.
cat >"$work/remind.sh" <<'END'
set -eu
entry=$HOME/.config/autostart/mandua-remind.desktop
state=$HOME/mandua-notes/.mandua/reminders
"$1" remind on >/dev/null
grep -qxF "Exec=\"$1\" \"remind\" \"run\"" "$entry"
tries=100
until [ -s "$state" ]; do
  tries=$((tries - 1))
  [ "$tries" -gt 0 ] || exit 1
  sleep 0.1
done
"$1" remind off >/dev/null
[ ! -e "$entry" ]
END
here dbus-run-session -- sh "$work/remind.sh" "$image" || fail "no reminders from the AppImage"
echo "  passed: mounted AppImage"
echo "release test passed"
