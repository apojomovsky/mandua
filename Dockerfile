FROM debian:bookworm-slim@sha256:8fc23199a66929a35c183c2592c022cd5a99f07fd512fc0e1b9cee4b7329fe2c

RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential ca-certificates clang-format clang-tidy cmake curl doxygen git \
    ninja-build pkg-config python3 tar unzip zip \
    && rm -rf /var/lib/apt/lists/*

# Desktop UI: wxWidgets and fonts, plus a virtual X server for its tests.
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    fonts-inter fonts-jetbrains-mono fonts-noto-color-emoji imagemagick \
    libgtk-3-dev libwxgtk3.2-dev openbox x11-utils xauth xdotool xvfb \
    && rm -rf /var/lib/apt/lists/*

ARG VCPKG_REV=74e6536215718009aae747d86d84b78376bf9e09
RUN git clone https://github.com/microsoft/vcpkg.git /opt/vcpkg \
    && git -C /opt/vcpkg checkout --detach "${VCPKG_REV}" \
    && /opt/vcpkg/bootstrap-vcpkg.sh -disableMetrics \
    && chmod -R a+rwX /opt/vcpkg

ENV VCPKG_ROOT=/opt/vcpkg
WORKDIR /workspace
