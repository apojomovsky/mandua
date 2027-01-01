# Checks the model of the protocol with ProVerif; see specs/models. Nothing of it is in what
# people install.
FROM ocaml/opam:debian-12-ocaml-4.14
RUN sudo apt-get update && sudo apt-get install -y --no-install-recommends pkg-config libgtk2.0-dev libexpat1-dev
RUN opam update -y && opam install -y --assume-depexts proverif.2.05
