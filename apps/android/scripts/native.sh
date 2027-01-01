#!/bin/sh
# Compiles the C++ part of the app inside its image, and puts it where Gradle takes it.
# Usage: native.sh <build folder>
set -eu

build=$1
configure() {
  folder=$1
  shift
  [ -f "$folder/build.ninja" ] || cmake -S . -B "$folder" -G Ninja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
    -DCMAKE_TOOLCHAIN_FILE=/opt/vcpkg/scripts/buildsystems/vcpkg.cmake "$@"
}
copy() {
  cmp -s "$1" "$2" || cp "$1" "$2"
}

# For this computer, as the tests in Kotlin run here.
configure "$build/computer" -DMANDUA_GUI=OFF
cmake --build "$build/computer" --target mandua_android

phone() {
  abi=$1
  # The compiler of the NDK, not the one of the image.
  unset CC CXX LDFLAGS
  configure "$build/$abi" -DVCPKG_TARGET_TRIPLET="$2" \
    -DVCPKG_CHAINLOAD_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-30 \
    -DMANDUA_ENGINE="/opt/merman-$abi" -DMANDUA_REACH="/opt/reach-$abi" \
    -DBUILD_TESTING="$3"
  cmake --build "$build/$abi" -j$(($(nproc) / 2 + 1))
  mkdir -p "$build/jniLibs/$abi"
  llvm-strip-22 --strip-unneeded -o "$build/$abi/stripped.so" "$build/$abi/libmandua_android.so"
  copy "$build/$abi/stripped.so" "$build/jniLibs/$abi/libmandua_android.so"
  copy "/opt/merman-$abi/lib/libmerman_ffi.so" "$build/jniLibs/$abi/libmerman_ffi.so"
  copy "/opt/reach-$abi/lib/libmandua_reach.so" "$build/jniLibs/$abi/libmandua_reach.so"
}
# Side by side; the tests of the core run in the emulator.
phone x86_64 x64-android ON &
emulated=$!
phone arm64-v8a arm64-android OFF
wait "$emulated"

mkdir -p "$build/assets/fonts"
for font in /opt/fonts/*; do copy "$font" "$build/assets/fonts/${font##*/}"; done
# Of everything that goes inside of the app.
{
  title() { printf '\n\n%s\n\n' "$1"; }
  echo "Mandu'a"
  echo
  cat LICENSE
  for package in "$build"/arm64-v8a/vcpkg_installed/arm64-android/share/*/copyright; do
    name=${package%/copyright}
    name=${name##*/}
    case $name in catch2 | vcpkg-*) continue ;; esac
    title "$name"
    cat "$package"
  done
  title "Inter" && cat /usr/share/doc/fonts-inter/copyright
  title "JetBrains Mono" && cat /usr/share/doc/fonts-jetbrains-mono/copyright
  title "merman" && cat /opt/merman/licences/LICENSE-MIT /opt/merman/licences/THIRD_PARTY_NOTICES.md
  title "Jetpack Compose, AndroidX, Kotlin, its libraries, and parts of merman"
  cat /opt/merman/licences/LICENSE-APACHE
  title "iroh" && cat /opt/reach/licences/LICENCES.txt
} >"$build/licences.txt"
copy "$build/licences.txt" "$build/assets/licences.txt"
