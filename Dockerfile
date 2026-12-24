# Draws diagrams. Compiled apart, as nothing else needs Rust. Optimised for size,
# and without the parts whose licence is not permissive (layout-elk).
FROM debian:trixie-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979 AS diagrams
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    ca-certificates gcc libc6-dev xz-utils && rm -rf /var/lib/apt/lists/*
ADD --checksum=sha256:98ee6bec240e1cfe944f17e7092412dc5ef6e008484bb668c6936d35a7d15acd \
    https://static.rust-lang.org/dist/rust-1.100.0-x86_64-unknown-linux-gnu.tar.xz /rust.tar.xz
ADD --checksum=sha256:1d757307a6e99aa4dd66110def278406dfd79c16c06fdfe36d0c2e440b664ec7 \
    https://github.com/Latias94/merman/archive/refs/tags/v0.13.1.tar.gz /merman.tar.gz
RUN mkdir /rust /merman && tar xf /rust.tar.xz -C /rust --strip-components=1 \
    && /rust/install.sh --prefix=/usr/local --disable-ldconfig \
       --components=rustc,cargo,rust-std-x86_64-unknown-linux-gnu \
    && tar xf /merman.tar.gz -C /merman --strip-components=1 && rm -rf /rust /rust.tar.xz
WORKDIR /merman
ENV CARGO_PROFILE_RELEASE_OPT_LEVEL=s CARGO_PROFILE_RELEASE_LTO=fat \
    CARGO_PROFILE_RELEASE_CODEGEN_UNITS=1 CARGO_PROFILE_RELEASE_STRIP=symbols
RUN cargo rustc -p merman-ffi --lib --crate-type cdylib --release --locked --no-default-features \
      --features all-diagrams,svg,parity-svg,layout-dagre,layout-cytoscape,png,ascii,system-fonts \
      -- -C link-arg=-Wl,-soname,libmerman_ffi.so \
    && mkdir -p /opt/merman/lib /opt/merman/include /opt/merman/licences \
    && cp target/release/libmerman_ffi.so /opt/merman/lib/ \
    && cp crates/merman-ffi/include/*.h /opt/merman/include/ \
    && cp -R LICENSE-MIT LICENSE-APACHE THIRD_PARTY_NOTICES.md THIRD_PARTY_LICENSES \
       /opt/merman/licences/ \
    && echo 0.13.1 >/opt/merman/version

FROM debian:trixie-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979

# Everything, dependencies included, is compiled with Clang and linked with lld.
# g++ stays for libstdc++, which the system wxWidgets is built against.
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

# Desktop UI: wxWidgets and fonts, plus a virtual X server for its tests.
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    fonts-inter fonts-jetbrains-mono fonts-noto-color-emoji imagemagick \
    libgtk-3-dev librsvg2-common libwxgtk3.2-dev openbox x11-utils xauth xdotool xvfb \
    && rm -rf /var/lib/apt/lists/*

# Lets the desktop tests put pictures and files on the clipboard.
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    xclip \
    && rm -rf /var/lib/apt/lists/*

ARG VCPKG_REV=74e6536215718009aae747d86d84b78376bf9e09
RUN git clone https://github.com/microsoft/vcpkg.git /opt/vcpkg \
    && git -C /opt/vcpkg checkout --detach "${VCPKG_REV}" \
    && /opt/vcpkg/bootstrap-vcpkg.sh -disableMetrics \
    && chmod -R a+rwX /opt/vcpkg

COPY --from=diagrams /opt/merman /opt/merman

ENV VCPKG_ROOT=/opt/vcpkg
WORKDIR /workspace
