#!/bin/sh
# Sets up an always-on device as the app does, in a container that passes for
# another computer: with systemd, sshd and a user, and neither Docker nor Mandu'a.
# Usage: always_on.sh <development image> [debian|ubuntu|fedora]
set -eu

dev=$1
system=${2:-debian}
name=mandua-always-on-$$
work=$(mktemp -d)
mkdir "$work/ask"
password="river stone"
tester=

cleanup() {
  [ -z "$tester" ] || kill "$tester" 2>/dev/null || true
  docker rm -f "$name" "$name-app" >/dev/null 2>&1 || true
  docker network rm "$name" >/dev/null 2>&1 || true
  docker rmi "$name" "$name-app" >/dev/null 2>&1 || true
  rm -rf -- "$work"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

fail() {
  echo "always-on test: $1" >&2
  exit 1
}

case $system in
  debian) base=debian:trixie-slim ;;
  ubuntu) base=ubuntu:24.04 ;;
  fedora) base=fedora:latest ;;
  *) fail "no such system: $system" ;;
esac
if [ "$system" = fedora ]; then
  packages="dnf -y -q install systemd openssh-server polkit procps-ng iptables-nft"
  ready="ssh-keygen -A && systemctl enable sshd"
else
  packages="apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq \
--no-install-recommends systemd systemd-sysv dbus libpam-systemd polkitd openssh-server procps iptables"
  ready=true
fi
docker build -q -t "$name" - >/dev/null <<END || fail "no other computer"
FROM $base
RUN { $packages; } >/dev/null 2>&1
RUN useradd -m -s /bin/bash ana && echo "ana:$password" | chpasswd && $ready
STOPSIGNAL SIGRTMIN+3
CMD ["/sbin/init"]
END
docker build -q -t "$name-app" - >/dev/null <<END || fail "no computer with the app"
FROM $dev
RUN { apt-get update -qq && apt-get install -y -qq --no-install-recommends openssh-client; } >/dev/null 2>&1
END

docker network create "$name" >/dev/null
# What systemd needs. It sees nothing of this computer.
docker run -d --name "$name" --network "$name" --cgroupns=private \
  --cap-add SYS_ADMIN --cap-add NET_ADMIN --security-opt seccomp=unconfined \
  --security-opt apparmor=unconfined --security-opt writable-cgroups=true \
  --tmpfs /run --tmpfs /run/lock --tmpfs /tmp "$name" >/dev/null
there() { docker exec "$name" "$@"; }
address() {
  docker container inspect -f '{{range .NetworkSettings.Networks}}{{.IPAddress}}{{end}}' "$name"
}
# 0016 is 22.
enters() {
  tries=100
  until there grep -q ':0016 .* 0A ' /proc/net/tcp 2>/dev/null; do
    tries=$((tries - 1))
    [ "$tries" -gt 0 ] || fail "the other computer does not start"
    sleep 0.2
  done
}
enters
host=$(address)

docker run --rm --init --name "$name-app" --network "$name" --tmpfs /tmp:exec,mode=1777 \
  --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/workspace:ro" -w /workspace \
  -v "$PWD/.build/passwd:/etc/passwd:ro" -v "$work/ask:/ask" -e ALWAYS_ON_ASK=/ask \
  -e ALWAYS_ON_HOST="$host" -e ALWAYS_ON_PASSWORD="$password" \
  -e ALWAYS_ON_PROGRAMS=/workspace/.build/stage \
  "$name-app" .build/mandua_core_tests '[always-on]' &
tester=$!

while kill -0 "$tester" 2>/dev/null; do
  for asked in "$work"/ask/*; do
    [ -e "$asked" ] || continue
    case ${asked##*/} in
      block) there iptables -A INPUT -p tcp ! --dport 22 -j DROP ;;
      unblock) there iptables -D INPUT -p tcp ! --dport 22 -j DROP ;;
      check-nothing-left)
        left=$(there find /home/ana -name '*mandua*')
        [ -z "$left" ] || fail "left behind: $left"
        [ ! -n "$(there ls /var/lib/systemd/linger)" ] || fail "left the user lingering"
        ;;
      restart)
        docker restart "$name" >/dev/null
        enters
        [ "$(address)" = "$host" ] || fail "the other computer got another address"
        ;;
      change-key)
        there sh -c 'rm /etc/ssh/ssh_host_* && ssh-keygen -A >/dev/null &&
          { systemctl restart ssh 2>/dev/null || systemctl restart sshd; }'
        enters
        ;;
    esac
    rm "$asked"
  done
  sleep 0.1
done
wait "$tester" || {
  tester=
  there sh -c 'ls -la /home/ana /home/ana/.local/lib/mandua-server; journalctl -q -n 30 --no-pager' >&2 || true
  fail "failed on $system"
}
tester=
echo "always-on test passed on $system"
