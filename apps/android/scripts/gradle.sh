#!/bin/sh
# Builds the Kotlin part of the app, inside its image.
# Usage: gradle.sh <build folder> apk|bundle|test|phone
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
  bundle)
    run -Pmandua.bundle=yes :app:bundleRelease :app:packageReleaseUniversalApk
    take app/outputs/bundle/release/app-release.aab mandua.aab
    found=$(unzip -Z1 "$build/apk/mandua.aab" 'base/lib/*' | cut -d/ -f3 | sort -u | tr '\n' ' ')
    [ "$found" = "arm64-v8a x86_64 " ] || { echo "It is for other phones too: $found"; exit 1; }
    # The store knows who sends it by the key of the releases.
    if [ -f .cache/android/key-rsa.p12 ]; then
      jarsigner -keystore .cache/android/key-rsa.p12 -storepass mandua \
        -signedjar "$build/apk/signed.aab" "$build/apk/mandua.aab" mandua >/dev/null
      mv "$build/apk/signed.aab" "$build/apk/mandua.aab"
    fi
    # What phones get from it, in one file, to try it.
    take app/outputs/apk_from_bundle/release/app-release-universal.apk from-bundle.apk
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
