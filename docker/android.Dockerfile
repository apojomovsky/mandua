# Development image of the Android app: the one for the other programs (BASE), so that
# the core has the same libraries, plus the Android tools. ENGINE is the stage of
# dev.Dockerfile that has the patched source of the diagram engine. Built by
# `make android-image`, which means accepting the licences of the Android SDK.
#
# ENGINES names where the engine for phones comes from: the stage that compiles it, which
# takes long, or the image of scripts/engine_image.sh, which has it. ENGINE is then not used.
ARG BASE ENGINE ENGINES=compiled
FROM ${BASE} AS tools
# What the emulator and its window need, and Java.
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    libasound2t64 libgl1 libnss3 libpulse0 libxcb-cursor0 libxcb-icccm4 libxcb-image0 \
    libxcb-keysyms1 libxcb-randr0 libxcb-render-util0 libxcb-shape0 libxcb-xinerama0 \
    libxcomposite1 libxcursor1 libxdamage1 libxi6 libxkbcommon-x11-0 libxkbfile1 libxtst6 \
    openjdk-21-jdk-headless && rm -rf /var/lib/apt/lists/*
ENV JAVA_HOME=/usr/lib/jvm/java-21-openjdk-amd64 ANDROID_HOME=/opt/android \
    ANDROID_NDK_HOME=/opt/android/ndk/30.0.16248370
ENV PATH=/opt/gradle/bin:${ANDROID_HOME}/platform-tools:${ANDROID_HOME}/emulator:${PATH}
ADD --checksum=sha256:b2e9488498a2495d12f499d55c9a16fc48b1961ef051d384e13276e333de9f9b \
    https://services.gradle.org/distributions/gradle-9.9.4-bin.zip /gradle.zip
RUN unzip -q /gradle.zip -d /opt && mv /opt/gradle-* /opt/gradle && rm /gradle.zip
# Exact versions, taken one by one: the manager of the SDK would get the latest ones,
# and reports what it does to Google. Each archive has a single folder, which moves to
# where the tools look for it.
ADD --checksum=sha256:214548146cadb2ca3508143d8a1d4be4c59de5bb837253e3ede89ed74cf450d1 \
    https://dl.google.com/android/repository/platform-tools_r37.0.3-linux.zip /sdk/platform-tools/archive.zip
ADD --checksum=sha256:cadf0a541847820ea3d8ffc5c192562a18376cf9ba510bf9659c772f9a442184 \
    https://dl.google.com/android/repository/platform-37.1_r01.zip /sdk/platforms/android-37.1/archive.zip
ADD --checksum=sha256:01af179347cbcd9c208b7f8171f7b21f6dd1d2f85bcd15e88caa51d5d7b86060 \
    https://dl.google.com/android/repository/build-tools_r37_linux.zip /sdk/build-tools/37.0.0/archive.zip
ADD --checksum=sha256:753611f410d002cfcd3f3dc2ef49aad532089d3180b436c060a90bf0fcb64df2 \
    https://dl.google.com/android/repository/android-ndk-r30-linux.zip /sdk/ndk/30.0.16248370/archive.zip
ADD --checksum=sha256:a4405349d8a9c52136ab7861e5331dc40e85574bd91cb8889a298a2ff4c52e26 \
    https://dl.google.com/android/repository/emulator-linux_x64-16970787.zip /sdk/emulator/archive.zip
ADD --checksum=sha256:a80ad9f0f8b487df146df1c1412ee4744ba95dde471b601843b8039616be28d2 \
    https://dl.google.com/android/repository/sys-img/android/x86_64-37.0_r06.zip /sdk/system-images/android-37.0/default/x86_64/archive.zip
RUN cd /sdk && find . -name archive.zip -printf '%h\n' | while read -r part; do \
      mkdir -p "/opt/android/$(dirname "$part")" /unpacked \
      && unzip -q "$part/archive.zip" -d /unpacked \
      && mv /unpacked/* "/opt/android/$part" && rm -r /unpacked || exit 1; \
    done && rm -r /sdk && chmod -R a+rX /opt/android

# The diagram engine, as in dev.Dockerfile, for phones and for the emulator.
FROM ${ENGINE} AS diagrams
COPY --from=tools /opt/android/ndk/30.0.16248370/toolchains/llvm/prebuilt/linux-x86_64 /ndk
RUN for abi in aarch64 x86_64; do \
      name=$(echo $abi | tr a-z A-Z); \
      export CARGO_TARGET_${name}_LINUX_ANDROID_LINKER=/ndk/bin/$abi-linux-android28-clang; \
      cargo rustc -p merman-ffi --lib --crate-type cdylib --release --locked --no-default-features \
        --features all-diagrams,svg,parity-svg,layout-dagre,layout-cytoscape,png,ascii,system-fonts \
        --target $abi-linux-android -Zbuild-std=std,panic_unwind \
        -Zbuild-std-features=optimize_for_size,panic-unwind \
        -- -C link-arg=-Wl,-soname,libmerman_ffi.so \
           -C link-arg=-Wl,--icf=all,--pack-dyn-relocs=android,-z,max-page-size=16384 \
      || exit 1; \
      mkdir -p /opt/android-merman/$abi/lib; \
      cp target/$abi-linux-android/release/libmerman_ffi.so /opt/android-merman/$abi/lib/ || exit 1; \
    done
RUN cd /reach && for abi in aarch64 x86_64; do \
      name=$(echo $abi | tr a-z A-Z); clang=/ndk/bin/$abi-linux-android28-clang; \
      export CARGO_TARGET_${name}_LINUX_ANDROID_LINKER=$clang \
        CC_${abi}_linux_android=$clang AR_${abi}_linux_android=/ndk/bin/llvm-ar; \
      cargo rustc --lib --crate-type cdylib --release --locked \
        --target $abi-linux-android -Zbuild-std=std,panic_unwind \
        -Zbuild-std-features=optimize_for_size,panic-unwind \
        -- -C link-arg=-Wl,-soname,libmandua_reach.so \
           -C link-arg=-Wl,--gc-sections,--icf=all,--pack-dyn-relocs=android,-z,max-page-size=16384 \
      || exit 1; \
      mkdir -p /opt/android-reach/$abi/lib; \
      cp target/$abi-linux-android/release/libmandua_reach.so /opt/android-reach/$abi/lib/ || exit 1; \
    done

FROM scratch AS compiled
COPY --from=diagrams /opt/android-merman /opt/android-merman
COPY --from=diagrams /opt/android-reach /opt/android-reach

FROM ${ENGINES} AS engines

FROM tools
# Formats Kotlin: java -jar /opt/ktfmt.jar --kotlinlang-style <files>
ADD --chmod=644 --checksum=sha256:5b3d5286fd2defcc7dc8e28c21ddf156cc6b2d8682bdcd929ce4333e7a6201f2 \
    https://maven-central.storage-download.googleapis.com/maven2/com/facebook/ktfmt/0.64/ktfmt-0.64-with-dependencies.jar /opt/ktfmt.jar
# The description that the manager of the SDK would leave. The build of the app does not
# understand the one in the archive, which has a version with a point.
COPY <<'END' /opt/android/platforms/android-37.1/package.xml
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<common:repository
    xmlns:common="http://schemas.android.com/repository/android/common/02"
    xmlns:sdk="http://schemas.android.com/sdk/android/repo/repository2/03"
    xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance">
  <localPackage path="platforms;android-37.1" obsolete="false">
    <type-details xsi:type="sdk:platformDetailsType">
      <api-level>37.1</api-level>
      <codename></codename>
      <extension-level>23</extension-level>
      <base-extension>true</base-extension>
      <layoutlib api="15"/>
    </type-details>
    <revision>
      <major>1</major>
    </revision>
    <display-name>Android SDK Platform 37.1</display-name>
  </localPackage>
</common:repository>
END
COPY --from=engines /opt/android-merman/aarch64 /opt/merman-arm64-v8a
COPY --from=engines /opt/android-merman/x86_64 /opt/merman-x86_64
COPY --from=engines /opt/android-reach/aarch64 /opt/reach-arm64-v8a
COPY --from=engines /opt/android-reach/x86_64 /opt/reach-x86_64
# The triplets of vcpkg, made smaller as in dev.Dockerfile.
RUN for name in arm64 x64; do \
      sed "s#triplets/x64-linux#triplets/$name-android#" /opt/overlay/triplets/x64-linux.cmake \
        >/opt/overlay/triplets/$name-android.cmake; \
      for part in merman reach; do \
        cp -R /opt/$part/include /opt/$part/version /opt/$part/licences \
          /opt/$part-$(test $name = x64 && echo x86_64 || echo arm64-v8a)/; \
      done; \
    done
