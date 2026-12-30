#!/bin/sh
# Builds the Kotlin part of the app, inside its image.
# Usage: gradle.sh <build folder> apk|test|phone
set -eu

build=$1
key=.cache/android/key.p12
if [ ! -f "$key" ]; then
  keytool -genkeypair -keystore "$key" -storetype PKCS12 -storepass mandua -alias mandua \
    -keyalg EC -groupname secp256r1 -validity 36500 -dname "CN=Mandua" >/dev/null 2>&1
fi
run() {
  gradle -p apps/android --project-cache-dir "../../$build/gradle/project" --no-daemon \
    --console=plain --warning-mode=all "$@"
}
take() {
  mkdir -p "$build/apk"
  cp "$build/gradle/$1" "$build/apk/$2"
}

take_app() {
  take app/outputs/apk/release/app-arm64-v8a-release.apk mandua.apk
  # With the key of the releases, it updates the app of a release.
  if [ -f .cache/android/key-rsa.p12 ]; then
    "$(ls -d "$ANDROID_HOME"/build-tools/*/ | sort -V | tail -n 1)apksigner" sign \
      --ks .cache/android/key-rsa.p12 --ks-pass pass:mandua --ks-key-alias mandua \
      --lineage apps/android/key.lineage --rotation-min-sdk-version 28 \
      --v1-signing-enabled false --v2-signing-enabled false "$build/apk/mandua.apk"
    rm -f "$build/apk/mandua.apk.idsig"
  fi
  take app/outputs/apk/release/app-x86_64-release.apk mandua-emulator.apk
}

case $2 in
  apk)
    run :app:assembleRelease
    take_app
    ;;
  test) run :app:testDebugUnitTest :app:lintDebug ;;
  phone)
    run :app:assembleRelease :app:assembleDebug :app:assembleDebugAndroidTest \
      :journeys:assembleRelease
    take_app
    take app/outputs/apk/debug/app-x86_64-debug.apk debug.apk
    take app/outputs/apk/androidTest/debug/app-debug-androidTest.apk debug-tests.apk
    take journeys/outputs/apk/release/journeys-release.apk journeys.apk
    ;;
esac
