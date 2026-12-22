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

ENV VCPKG_ROOT=/opt/vcpkg
WORKDIR /workspace
