# Draws diagrams, and reaches other networks. Compiled apart, as nothing else needs Rust. Optimised for size, the
# standard library of Rust included, except for what turns drawings into pictures. Those
# are hardly compressed, as they stay in memory: that took most of the time. Without
# the parts whose licence is not permissive (layout-elk).
FROM debian:trixie-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979 AS diagrams
# Packages come from one fixed day of the archive, so that building months
# later gives the same ones. Moving the day changes every package at once.
RUN sed -i \
    -e 's#http://deb.debian.org/debian-security#http://snapshot.debian.org/archive/debian-security/20261229T000000Z#' \
    -e 's#http://deb.debian.org/debian#http://snapshot.debian.org/archive/debian/20261229T000000Z#' \
    /etc/apt/sources.list.d/debian.sources \
    && printf 'Acquire::Check-Valid-Until "false";\n' >/etc/apt/apt.conf.d/99-snapshot
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    ca-certificates gcc libc6-dev lld xz-utils && rm -rf /var/lib/apt/lists/*
ADD --checksum=sha256:98ee6bec240e1cfe944f17e7092412dc5ef6e008484bb668c6936d35a7d15acd \
    https://static.rust-lang.org/dist/rust-1.100.0-x86_64-unknown-linux-gnu.tar.xz /rust.tar.xz
ADD --checksum=sha256:107afa7819b500c573b21a160b08f1a20bc2dfd99550717e1ffbbdb09da7ec6e \
    https://static.rust-lang.org/dist/rust-src-1.100.0.tar.xz /rust-src.tar.xz
ADD --checksum=sha256:1d757307a6e99aa4dd66110def278406dfd79c16c06fdfe36d0c2e440b664ec7 \
    https://github.com/Latias94/merman/archive/refs/tags/v0.13.1.tar.gz /merman.tar.gz
RUN mkdir /rust /rust-src /merman && tar xf /rust.tar.xz -C /rust --strip-components=1 \
    && /rust/install.sh --prefix=/usr/local --disable-ldconfig \
       --components=rustc,cargo,rust-std-x86_64-unknown-linux-gnu \
    && tar xf /rust-src.tar.xz -C /rust-src --strip-components=1 \
    && /rust-src/install.sh --prefix=/usr/local --disable-ldconfig \
    && tar xf /merman.tar.gz -C /merman --strip-components=1 \
    && rm -rf /rust /rust-src /rust.tar.xz /rust-src.tar.xz
WORKDIR /merman
ENV CARGO_PROFILE_RELEASE_OPT_LEVEL=z CARGO_PROFILE_RELEASE_LTO=fat \
    CARGO_PROFILE_RELEASE_CODEGEN_UNITS=1 CARGO_PROFILE_RELEASE_STRIP=symbols \
    RUSTC_BOOTSTRAP=1 RUSTFLAGS=-Zlocation-detail=none
RUN sed -i 's/^\( *\)encoder.set_depth(.*/&\n\1encoder.set_compression(png::Compression::Fastest);/' \
      crates/merman-export/src/raster.rs \
    && grep -q Compression::Fastest crates/merman-export/src/raster.rs \
    && sed -i 's/map_or("hidden", |(_, value)| value.as_ref())/map_or("visible", |(_, value)| value.as_ref())/' \
      crates/merman-render-core/src/svg_fallback.rs \
    && grep -q 'map_or("visible"' crates/merman-render-core/src/svg_fallback.rs \
    && for crate in tiny-skia tiny-skia-path png fdeflate crc32fast simd-adler32 merman-export; do \
         printf '[profile.release.package.%s]\nopt-level = 3\n' "$crate" >>Cargo.toml; \
       done
# Measuring text and writing PDF files, with what the engine has for its own.
COPY add.sh mandua_pdf.h mandua_pdf.rs /engine/
RUN sh /engine/add.sh /merman /engine
RUN cargo rustc -p merman-ffi --lib --crate-type cdylib --release --locked --no-default-features \
      --features all-diagrams,svg,parity-svg,layout-dagre,layout-cytoscape,png,ascii,system-fonts \
      --target x86_64-unknown-linux-gnu -Zbuild-std=std,panic_unwind \
      -Zbuild-std-features=optimize_for_size,panic-unwind \
      -- -C link-arg=-fuse-ld=lld -C link-arg=-Wl,-soname,libmerman_ffi.so \
         -C link-arg=-Wl,--icf=all,-z,pack-relative-relocs \
    && mkdir -p /opt/merman/lib /opt/merman/include /opt/merman/licences \
    && cp target/x86_64-unknown-linux-gnu/release/libmerman_ffi.so /opt/merman/lib/ \
    && cp crates/merman-ffi/include/*.h /opt/merman/include/ \
    && cp -R LICENSE-MIT LICENSE-APACHE THIRD_PARTY_NOTICES.md THIRD_PARTY_LICENSES \
       /opt/merman/licences/ \
    && echo 0.13.1 >/opt/merman/version
# Reaches the always-on device from another network. Apart, so that those who stay at
# home do not load it.
COPY reach /reach
RUN cd /reach && cargo rustc --lib --crate-type cdylib --release --locked \
      --target x86_64-unknown-linux-gnu -Zbuild-std=std,panic_unwind \
      -Zbuild-std-features=optimize_for_size,panic-unwind \
      -- -C link-arg=-fuse-ld=lld -C link-arg=-Wl,-soname,libmandua_reach.so \
         -C link-arg=-Wl,--gc-sections,--icf=all,-z,pack-relative-relocs \
    && cargo build --example relay --locked \
    && mkdir -p /opt/reach/lib /opt/reach/bin /opt/reach/licences /reach-licences \
    && cp target/x86_64-unknown-linux-gnu/release/libmandua_reach.so /opt/reach/lib/ \
    && strip -o /opt/reach/bin/relay target/debug/examples/relay \
    && cp -R include /opt/reach/ \
    && sh licences.sh /opt/reach/licences/LICENCES.txt /reach-licences \
    && sed -n '/^iroh = /s/.*"=\([0-9.]*\)".*/\1/p' Cargo.toml >/opt/reach/version \
    && grep -q . /opt/reach/version

# The fonts of an installed app: every character, without the other shapes that some
# have and nothing asks for.
FROM debian:trixie-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979 AS fonts
# Packages of a fixed day, as above.
RUN sed -i \
    -e 's#http://deb.debian.org/debian-security#http://snapshot.debian.org/archive/debian-security/20261229T000000Z#' \
    -e 's#http://deb.debian.org/debian#http://snapshot.debian.org/archive/debian/20261229T000000Z#' \
    /etc/apt/sources.list.d/debian.sources \
    && printf 'Acquire::Check-Valid-Until "false";\n' >/etc/apt/apt.conf.d/99-snapshot
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    fonts-inter fonts-jetbrains-mono fonttools && rm -rf /var/lib/apt/lists/*
RUN mkdir /opt/fonts && for style in Regular Italic Bold BoldItalic; do \
      for font in opentype/inter/Inter-$style.otf \
                  truetype/jetbrains-mono/JetBrainsMono-$style.ttf; do \
        pyftsubset "/usr/share/fonts/$font" --unicodes='*' \
          --output-file="/opt/fonts/${font##*/}" || exit 1; \
      done; \
    done

FROM debian:trixie-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979

# Packages of a fixed day, as above. This stage is the image that the
# Android and Windows images are made from, so they inherit the day.
RUN sed -i \
    -e 's#http://deb.debian.org/debian-security#http://snapshot.debian.org/archive/debian-security/20261229T000000Z#' \
    -e 's#http://deb.debian.org/debian#http://snapshot.debian.org/archive/debian/20261229T000000Z#' \
    /etc/apt/sources.list.d/debian.sources \
    && printf 'Acquire::Check-Valid-Until "false";\n' >/etc/apt/apt.conf.d/99-snapshot

# Everything, dependencies included, is compiled with Clang and linked with lld.
# g++ stays for libstdc++.
ARG LLVM=22
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    autoconf automake build-essential ca-certificates clang-${LLVM} clang-format-${LLVM} \
    clang-tidy-${LLVM} cmake curl doxygen git libtool linux-libc-dev lld-${LLVM} llvm-${LLVM} \
    ninja-build pkg-config python3 tar unzip zip \
    && rm -rf /var/lib/apt/lists/* \
    && for tool in clang clang++ clang-format clang-tidy run-clang-tidy lld ld.lld llvm-ar llvm-ranlib; do \
         ln -s "/usr/bin/${tool}-${LLVM}" "/usr/local/bin/${tool}"; \
       done
ENV CC=clang CXX=clang++ LDFLAGS=-fuse-ld=lld

# Desktop UI: GTK and fonts, plus a virtual X server for its tests.
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    fonts-inter fonts-jetbrains-mono fonts-noto-color-emoji imagemagick \
    libexpat1-dev libgtk-3-dev libjpeg62-turbo-dev libpng-dev librsvg2-common libsm-dev \
    openbox x11-utils xauth xdotool xvfb zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*

# Lets the desktop tests put pictures and files on the clipboard.
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    xclip \
    && rm -rf /var/lib/apt/lists/*

# wxWidgets, to be part of the desktop app: optimised for size, without the parts
# that the app does not use.
ADD --checksum=sha256:c74784904109d7229e6894c85cfa068f1106a4a07c144afd78af41f373ee0fe6 \
    https://github.com/wxWidgets/wxWidgets/releases/download/v3.2.8/wxWidgets-3.2.8.tar.bz2 /wx.tar.bz2
RUN mkdir -p /wx/build /opt/wx/licences && tar xf /wx.tar.bz2 -C /wx --strip-components=1 \
    && cd /wx/build \
    && ../configure --prefix=/opt/wx --with-gtk=3 --disable-shared --disable-debug_flag \
       --disable-mediactrl --disable-propgrid --disable-ribbon --disable-richtext \
       --disable-webview --disable-xrc --without-gtkprint --without-libmspack \
       --without-libnotify --without-libtiff --without-opengl --with-expat=sys \
       --with-libjpeg=sys --with-libpng=sys --with-regex=builtin --with-zlib=sys \
       CFLAGS="-Os -ffunction-sections -fdata-sections" \
       CXXFLAGS="-Os -ffunction-sections -fdata-sections" \
    && make -j"$(nproc)" && make install \
    && cp ../docs/licence.txt ../docs/lgpl.txt /opt/wx/licences/ \
    && cp ../3rdparty/pcre/LICENCE /opt/wx/licences/pcre \
    && cp ../src/stc/scintilla/License.txt /opt/wx/licences/scintilla \
    && cd / && rm -rf /wx /wx.tar.bz2

ARG VCPKG_REV=74e6536215718009aae747d86d84b78376bf9e09
RUN git clone https://github.com/microsoft/vcpkg.git /opt/vcpkg \
    && git -C /opt/vcpkg checkout --detach "${VCPKG_REV}" \
    && /opt/vcpkg/bootstrap-vcpkg.sh -disableMetrics \
    && chmod -R a+rwX /opt/vcpkg

# Libraries are optimised for size, except the one that derives keys and encrypts
# notes. OpenSSL is there for TLS 1.2 and 1.3, so it goes without old and rare
# algorithms, and without what only makes AVX-512 processors faster.
COPY <<'END' /opt/overlay/triplets/x64-linux.cmake
include(/opt/vcpkg/triplets/x64-linux.cmake)
if(NOT PORT STREQUAL "libsodium")
  set(VCPKG_C_FLAGS "-ffunction-sections -fdata-sections")
  set(VCPKG_CXX_FLAGS "${VCPKG_C_FLAGS}")
  set(VCPKG_C_FLAGS_RELEASE "-Os")
  set(VCPKG_CXX_FLAGS_RELEASE "-Os")
  set(VCPKG_CMAKE_CONFIGURE_OPTIONS_RELEASE "-DCMAKE_C_FLAGS_RELEASE=-Os -DNDEBUG"
      "-DCMAKE_CXX_FLAGS_RELEASE=-Os -DNDEBUG")
endif()
END
COPY <<'END' /opt/overlay/openssl.cmake

list(REMOVE_ITEM CONFIGURE_OPTIONS enable-static-engine enable-capieng)
foreach(unused IN ITEMS argon2 aria bf blake2 camellia cast cmp cms comp ct des dsa dtls
        ec2m engine gost idea legacy lms md4 mdc2 ml-dsa ocb ocsp quic rc2 rc4 rmd160
        scrypt seed siphash siv slh-dsa sm2 sm3 sm4 srp srtp tls1 tls1_1 ts ui-console
        whirlpool)
  vcpkg_list(APPEND CONFIGURE_OPTIONS "no-${unused}")
endforeach()
foreach(file IN ITEMS modes/asm/aes-gcm-avx512 aes/asm/aesni-xts-avx512
        bn/asm/rsaz-2k-avx512 bn/asm/rsaz-3k-avx512 bn/asm/rsaz-4k-avx512)
  file(READ "${SOURCE_PATH}/crypto/${file}.pl" script)
  string(REGEX REPLACE "\nif \\(\\$(avx512[a-z]+)(>0)?\\)" "\n$\\1=0;\\0" changed "${script}")
  if(changed STREQUAL script)
    message(FATAL_ERROR "${file}.pl is not as expected")
  endif()
  file(WRITE "${SOURCE_PATH}/crypto/${file}.pl" "${changed}")
endforeach()
END
RUN mkdir /opt/overlay/ports && cp -R /opt/vcpkg/ports/openssl /opt/overlay/ports/ \
    && sed -i '/^# https:.*#enable-ec_nistp/e cat /opt/overlay/openssl.cmake' \
       /opt/overlay/ports/openssl/portfile.cmake \
    && grep -q 'IN ITEMS argon2' /opt/overlay/ports/openssl/portfile.cmake \
    && chmod -R a+rX /opt/overlay
# Version 1.0.23, which seals in a way that quantum computers do not open. It is newer
# than the other libraries; the hash is the one of its files.
RUN mkdir /opt/overlay/ports/libsodium \
    && git -C /opt/vcpkg archive 175f15b749b12df26a863aa492037c15d217a2ff \
       | tar -x -C /opt/overlay/ports/libsodium \
    && grep -q '"version": "1.0.23"' /opt/overlay/ports/libsodium/vcpkg.json \
    && chmod -R a+rX /opt/overlay
ENV VCPKG_OVERLAY_PORTS=/opt/overlay/ports VCPKG_OVERLAY_TRIPLETS=/opt/overlay/triplets

# Keeps what was compiled, so that the same is not compiled again. It only runs here:
# nothing of it goes in the programs.
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    ccache \
    && rm -rf /var/lib/apt/lists/*

# Independent readers of PDF files, for the tests of those that the apps make.
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    poppler-utils qpdf \
    && rm -rf /var/lib/apt/lists/*

COPY --from=diagrams /opt/merman /opt/merman
COPY --from=diagrams /opt/reach /opt/reach
COPY --from=fonts /opt/fonts /opt/fonts

ENV VCPKG_ROOT=/opt/vcpkg
WORKDIR /workspace
