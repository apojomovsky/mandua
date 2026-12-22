# Runtime image of the synchronization server; built by `make server-image`.
FROM debian:trixie-slim@sha256:faa19aad47c2bab02ff384beff2e98af8a452d6a089015a639b502e123d48979
RUN useradd --system --uid 10001 mandua && install -d -o mandua /data
COPY mandua-server /usr/local/bin/
USER mandua
VOLUME /data
EXPOSE 8787
ENTRYPOINT ["mandua-server", "/data", "--host", "0.0.0.0"]
