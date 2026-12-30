# Packs the files of a release, and takes pictures of the terminal app; used by
# `make release` and `make pictures`.
FROM debian:trixie-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979
# Packages of a fixed day, as in dev.Dockerfile.
RUN sed -i \
    -e 's#http://deb.debian.org/debian-security#http://snapshot.debian.org/archive/debian-security/20261229T000000Z#' \
    -e 's#http://deb.debian.org/debian#http://snapshot.debian.org/archive/debian/20261229T000000Z#' \
    /etc/apt/sources.list.d/debian.sources \
    && printf 'Acquire::Check-Valid-Until "false";\n' >/etc/apt/apt.conf.d/99-snapshot
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    desktop-file-utils fontconfig imagemagick lintian squashfs-tools xterm xvfb xdotool xauth && rm -rf /var/lib/apt/lists/*
# What an AppImage starts with: it mounts the rest and runs it.
ADD --checksum=sha256:2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d \
    --chmod=644 https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 \
    /appimage-runtime
WORKDIR /workspace
