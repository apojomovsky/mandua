#!/bin/sh
# Compiles the desktop app for Windows, inside the image of docker/windows.Dockerfile, and
# leaves it in .build/windows-trial, as a folder and as a zip file. With "tests", it leaves
# the tests of the core in .build/windows-tests/run instead, with what they need.
set -eu

build=.build/windows
testing=OFF
if [ "${1:-}" = tests ]; then
  build=.build/windows-tests
  testing=ON
fi
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=$testing \
  -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
  -DMANDUA_ENGINE=/opt/windows-merman -DVCPKG_APPLOCAL_DEPS=OFF \
  -DCMAKE_TOOLCHAIN_FILE=/opt/vcpkg/scripts/buildsystems/vcpkg.cmake \
  -DVCPKG_CHAINLOAD_TOOLCHAIN_FILE=/opt/mingw/toolchain.cmake \
  -DVCPKG_TARGET_TRIPLET=x64-mingw-mandua -DVCPKG_HOST_TRIPLET=x64-linux
if [ $testing = ON ]; then
  ninja -C "$build" mandua_core_tests
  mkdir -p "$build/run/fonts"
  cp "$build/mandua_core_tests.exe" /opt/windows-merman/lib/merman_ffi.dll "$build/run/"
  cp /opt/fonts/* "$build/run/fonts/"
  exit
fi
ninja -C "$build" mandua-gui

trial=.build/windows-trial
rm -rf "$trial"
mkdir -p "$trial/Mandua/fonts"
x86_64-w64-mingw32-strip -o "$trial/Mandua/mandua-gui.exe" "$build/mandua-gui.exe"
cp /opt/windows-merman/lib/merman_ffi.dll "$trial/Mandua/"
cp /opt/fonts/* "$trial/Mandua/fonts/"
(cd "$trial" && zip -qr mandua-windows-trial.zip Mandua)
ls -l "$trial" "$trial/Mandua"
