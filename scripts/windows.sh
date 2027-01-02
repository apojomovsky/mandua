#!/bin/sh
# Compiles the desktop app for Windows, inside the image of docker/windows.Dockerfile, and
# leaves it in .build/windows-trial, as an installer, a folder and a zip file. With "tests", it
# leaves the tests of the core in .build/windows-tests/run instead, with what they need.
set -eu
# The compilers of the toolchain, and not those of the image nor empty ones.
unset CC CXX LDFLAGS

build=.build/windows
testing=OFF
if [ "${1:-}" = tests ]; then
  build=.build/windows-tests
  testing=ON
fi
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=$testing \
  -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
  -DMANDUA_ENGINE=/opt/windows-merman -DMANDUA_REACH=/opt/windows-reach -DVCPKG_APPLOCAL_DEPS=OFF \
  -DCMAKE_TOOLCHAIN_FILE=/opt/vcpkg/scripts/buildsystems/vcpkg.cmake \
  -DVCPKG_CHAINLOAD_TOOLCHAIN_FILE=/opt/mingw/toolchain.cmake \
  -DVCPKG_TARGET_TRIPLET=x64-mingw-mandua -DVCPKG_HOST_TRIPLET=x64-linux
if [ $testing = ON ]; then
  ninja -C "$build" mandua_core_tests mandua-answer ssh-stand-in
  mkdir -p "$build/run/fonts"
  cp "$build/mandua_core_tests.exe" "$build/mandua-answer.exe" "$build/ssh-stand-in.exe" /opt/windows-merman/lib/merman_ffi.dll \
    /opt/windows-reach/lib/mandua_reach.dll "$build/run/"
  cp /opt/fonts/* "$build/run/fonts/"
  exit
fi
ninja -C "$build" mandua-gui mandua-answer

trial=.build/windows-trial
rm -rf "$trial"
mkdir -p "$trial/Mandua/fonts"
x86_64-w64-mingw32-strip -o "$trial/Mandua/mandua-gui.exe" "$build/mandua-gui.exe"
cp /opt/windows-merman/lib/merman_ffi.dll /opt/windows-reach/lib/mandua_reach.dll "$trial/Mandua/"
x86_64-w64-mingw32-strip -o "$trial/Mandua/mandua-answer.exe" "$build/mandua-answer.exe"
# What it puts in the computer of an always-on device, which has Linux.
mkdir -p "$trial/Mandua/server/lib"
cp .build/stage/mandua-server "$trial/Mandua/server/"
cp .build/stage/lib/libmandua.so .build/stage/lib/libmandua_reach.so "$trial/Mandua/server/lib/"
# For the notifications.
rsvg-convert -w 128 -h 128 assets/icon.svg -o "$trial/Mandua/mandua.png"
cp /opt/fonts/* "$trial/Mandua/fonts/"
sh scripts/windows_licences.sh "$build" "$trial/Mandua/licences"
# The uninstaller deletes only what it names.
for file in "$trial"/Mandua/*; do
  grep -qE "^  (Delete|RMDir /r) \"[\$]INSTDIR\\\\${file##*/}\"" apps/desktop/installer.nsi ||
    { echo "windows.sh: uninstalling leaves ${file##*/}" >&2; exit 1; }
done
# What the installer has at its left, twice as big for dense screens.
rsvg-convert -w 200 -h 200 assets/icon.svg -o "$build/side.png"
convert -size 328x628 xc:'#f3efe9' "$build/side.png" -gravity center -geometry +0-60 -composite \
  -type truecolor "BMP3:$build/side.bmp"
version=$(awk '/^project/ { print $3 }' CMakeLists.txt)
makensis -V2 -INPUTCHARSET UTF8 "-DVERSION=$version" "-DPROGRAM=$PWD/$trial/Mandua" \
  "-DICON=$PWD/$build/apps/desktop/generated/mandua.ico" "-DSIDE=$PWD/$build/side.bmp" \
  "-DOUTPUT=$PWD/$trial/mandua-windows-x86_64.exe" apps/desktop/installer.nsi
(cd "$trial" && zip -qr mandua-windows-trial.zip Mandua)
ls -l "$trial" "$trial/Mandua"
