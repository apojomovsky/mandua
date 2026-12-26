# Runtime image of the MCP server, for the computers of agents; built by
# `make agent-image`.
FROM debian:trixie-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979
COPY mandua mandua-mcp /usr/local/bin/
COPY lib/libmandua.so /usr/local/bin/lib/
ENV HOME=/tmp LANG=C.UTF-8
USER nobody
ENTRYPOINT ["mandua-mcp"]
