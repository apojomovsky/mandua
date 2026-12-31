#!/bin/sh
# Packs an installed program, the Android app and the installer for Windows, inside the image
# for that.
# Usage: release.sh <stage> <apk> <version> <time of the commit> <destination> <installer>
set -eu

stage=$1
apk=$2
version=$3
export SOURCE_DATE_EPOCH="$4"
out=$5
installer=$6
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
umask 022

mkdir -p "$out"
rm -f -- "$out"/mandua-* "$out/SHA256SUMS" "$out/tested"

# desktop <program> <icon>
desktop() {
  printf '%s\n' "[Desktop Entry]" "Type=Application" "Name=Mandu'a" \
    "Comment=Your second brain" "Exec=$1" "Icon=$2" "Categories=Office;" \
    "StartupWMClass=mandua-gui" "Terminal=false"
}

cp -R "$stage" "$work/mandua"
find "$work/mandua" -exec touch -h -d "@$SOURCE_DATE_EPOCH" {} +
tar -C "$work" --sort=name --owner=0 --group=0 --numeric-owner -cf - mandua |
  gzip -9n >"$out/mandua-linux-x86_64.tar.gz"

app=$work/app
mkdir -p "$app/usr/lib"
cp -R "$stage" "$app/usr/lib/mandua"
cat >"$app/AppRun" <<'END'
#!/bin/sh
# Opened from a desktop or a reminder it is the desktop app; with arguments, `mandua`.
program=$(dirname "$(readlink -f "$0")")/usr/lib/mandua
case "${1:-}" in
  "" | --hidden | --reminder=*) exec "$program/mandua-gui" "$@" ;;
esac
exec "$program/mandua" "$@"
END
chmod 755 "$app/AppRun"
desktop mandua mandua >"$app/mandua.desktop"
desktop-file-validate "$app/mandua.desktop"
cp "$stage/icon.svg" "$app/mandua.svg"
ln -s mandua.svg "$app/.DirIcon"
cat >"$app/usr/lib/mandua/licences/appimage-runtime" <<'END'
The first part of an AppImage is https://github.com/AppImage/type2-runtime, release
20251108, under the MIT licence. It contains libfuse (LGPL-2.1), squashfuse (BSD-2-Clause),
musl (MIT), zlib (Zlib) and zstd (BSD-3-Clause). Their sources, and how to build it again
with other versions of them, are there.
END
mksquashfs "$app" "$work/fs" -root-owned -noappend -no-progress -quiet -comp zstd \
  -Xcompression-level 19 >/dev/null
cat /appimage-runtime "$work/fs" >"$out/mandua-linux-x86_64.AppImage"
chmod 755 "$out/mandua-linux-x86_64.AppImage"

deb=$work/deb
mkdir -p "$deb/DEBIAN" "$deb/usr/lib" "$deb/usr/bin" "$deb/usr/share/applications" \
  "$deb/usr/share/icons/hicolor/scalable/apps" "$deb/usr/share/doc/mandua"
cp -R "$stage" "$deb/usr/lib/mandua"
# The package manager does this.
rm "$deb/usr/lib/mandua/install.sh"
ln -s ../lib/mandua/mandua "$deb/usr/bin/mandua"
desktop /usr/lib/mandua/mandua-gui mandua >"$deb/usr/share/applications/mandua.desktop"
cp "$stage/icon.svg" "$deb/usr/share/icons/hicolor/scalable/apps/mandua.svg"
{
  echo "Mandu'a, https://github.com/apojomovsky/mandua"
  echo "The licences of what it contains are in /usr/lib/mandua/licences."
  echo
  cat "$stage/licences/mandua"
} >"$deb/usr/share/doc/mandua/copyright"
cat >"$deb/DEBIAN/control" <<END
Package: mandua
Version: $version
Architecture: amd64
Maintainer: Alexis Pojomovsky <apojomovsky@users.noreply.github.com>
Installed-Size: $(du -sk "$deb/usr" | cut -f1)
Depends: libc6 (>= 2.38), libstdc++6 (>= 13), libgcc-s1, libgtk-3-0t64 | libgtk-3-0, libpng16-16t64 | libpng16-16, libfontconfig1, libuuid1, libx11-6, libxkbcommon0
Suggests: docker.io, openssh-client
Section: editors
Priority: optional
Homepage: https://github.com/apojomovsky/mandua
Description: offline-first notes in plain Markdown files
 Desktop and terminal apps for notes linked to each other, with pictures,
 diagrams and full-text search, an MCP server for AI agents, and end-to-end
 encrypted synchronization with a server of your own.
END
dpkg-deb --root-owner-group -Zxz -b "$deb" "$out/mandua-linux-amd64.deb" >/dev/null
lintian --fail-on error --suppress-tags \
  dir-or-file-in-opt,no-changelog,embedded-library,custom-library-search-path \
  "$out/mandua-linux-amd64.deb" >"$work/lintian" 2>&1 || { cat "$work/lintian" >&2; exit 1; }

cp "$apk" "$out/mandua-android-arm64.apk"
cp "$installer" "$out/mandua-windows-x86_64.exe"
cd "$out"
sha256sum mandua-* >SHA256SUMS
