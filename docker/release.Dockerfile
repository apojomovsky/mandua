# Packs the files of a release, and takes pictures of the terminal app; used by
# `make release` and `make pictures`.
FROM debian:trixie-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    desktop-file-utils fontconfig imagemagick lintian squashfs-tools xterm xvfb xdotool xauth && rm -rf /var/lib/apt/lists/*
# What an AppImage starts with: it mounts the rest and runs it.
ADD --checksum=sha256:2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d \
    --chmod=644 https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 \
    /appimage-runtime
WORKDIR /workspace
