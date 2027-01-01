# Runtime image of the MCP server, for the computers of agents; built by
# `make agent-image`.
FROM debian:trixie-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979
COPY mandua mandua-mcp mandua-pdf /usr/local/bin/
COPY lib/libmandua.so lib/libmandua_diagram.so lib/libmandua_reach.so lib/libmerman_ffi.so /usr/local/bin/lib/
# Exported documents look the same as from the apps.
COPY fonts /usr/local/bin/fonts
ENV HOME=/tmp LANG=C.UTF-8
USER nobody
ENTRYPOINT ["mandua-mcp"]
