#pragma once

// What runs in the other computer. Each one is given to sh after kTogether, and
// the values that it needs as variables. What it answers is in lines that begin
// with "mandua:", as what starts with the shell of the user may print too.

namespace mandua::sync {

/** @brief What the others have in common. Needs `run`, a name for this try. */
inline constexpr const char* kTogether = R"sh(
say() { printf 'mandua:%s=%s\n' "$1" "$2"; }
programs=$HOME/.local/lib/mandua-server
data=$HOME/mandua-server
units=$HOME/.config/systemd/user
unit=mandua-server.service
mark='# mandua-server'
XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$(id -u)}
export XDG_RUNTIME_DIR
# Nobody used it yet, so it can be replaced.
is_waiting() { [ -e "$data/waiting" ]; }
# An empty folder is nobody's data.
has_data() { [ -e "$data" ] && [ -n "$(ls -A "$data" 2>/dev/null || echo closed)" ]; }
is_ours() { [ "$(cat "$data/waiting" 2>/dev/null)" = "$run" ]; }
listens() {
  cat /proc/net/tcp /proc/net/tcp6 2>/dev/null |
    awk -v port="$(printf ':%04X' "$1")" '$4 == "0A" &&
      substr($2, length($2) - 4) == port { found = 1 } END { exit !found }'
}
stop_it() {
  if [ -e "$units/$unit" ]; then systemctl --user stop "$unit" 2>/dev/null; fi
  pid=$(cat "$programs/pid" 2>/dev/null) || return 0
  # After a restart that number may be of another program.
  if tr '\0' ' ' <"/proc/$pid/cmdline" 2>/dev/null | grep -qF "$programs/keep"; then
    kill "$pid" 2>/dev/null
  fi
  rm -f "$programs/pid"
}
start_it() {
  if [ -e "$units/$unit" ]; then
    systemctl --user start "$unit"
  elif [ -e "$programs/keep" ]; then
    setsid "$programs/keep" >/dev/null 2>&1 </dev/null &
  fi
}
without_line() { crontab -l 2>/dev/null | grep -vF "$mark"; }
forget_line() {
  if crontab -l 2>/dev/null | grep -qF "$mark"; then without_line | crontab -; fi
}
)sh";

/** @brief Looks, and changes nothing. Needs `port`. */
inline constexpr const char* kLook = R"sh(
say system "$(uname -s)"
say machine "$(uname -m)"
say libc "$(getconf GNU_LIBC_VERSION 2>/dev/null)"
say address "$(echo "${SSH_CONNECTION:-}" | cut -d' ' -f3)"
state=new
if has_data; then
  state=taken
  if is_waiting; then state=waiting; fi
elif command -v docker >/dev/null 2>&1; then
  # Those of `mandua server install`, wherever they have their data.
  found=$(timeout 10 docker ps -aq --filter label=mandua.directory 2>/dev/null)
  [ -z "$found" ] || state=taken
fi
say state "$state"
if [ "$state" = new ] && listens "$port"; then say port used; fi
if [ ! -w "$HOME" ]; then say home closed; fi
# For what comes next.
if [ "$state" != taken ]; then
  umask 077
  mkdir -p "$programs.new/lib" && say ready yes
fi
)sh";

/** @brief Keeps the program running, after kTogether. Needs `port`. */
inline constexpr const char* kKeeping = R"sh(
# A service of the user, which starts with the computer if the system lets them
# ask for that; otherwise cron does it.
as_service() {
  command -v systemctl >/dev/null 2>&1 || return 1
  systemctl --user show-environment >/dev/null 2>&1 || return 1
  if [ ! -e "/var/lib/systemd/linger/$(id -un)" ]; then
    loginctl --no-ask-password enable-linger >/dev/null 2>&1 || return 1
    : >"$programs/lingers"
  fi
  mkdir -p "$units"
  cat >"$units/$unit" <<END || return 1
[Unit]
Description=Mandu'a, always-on device

[Service]
ExecStart="%h/.local/lib/mandua-server/mandua-server" "%h/mandua-server" --host 0.0.0.0 --port $port --from-app
Restart=always
RestartSec=5
UMask=0077
NoNewPrivileges=yes
MemoryMax=512M

[Install]
WantedBy=default.target
END
  systemctl --user daemon-reload && systemctl --user enable "$unit" >/dev/null 2>&1 &&
    systemctl --user restart "$unit" && return
  rm -f "$units/$unit"
  return 1
}
with_cron() {
  cat >"$programs/keep" <<END || return 1
#!/bin/sh
# Keeps the always-on device of Mandu'a running.
cd "\$(dirname "\$0")" || exit 1
echo \$\$ >pid
trap 'kill "\$child" 2>/dev/null; exit 0' TERM INT
while :; do
  ./mandua-server "\$HOME/mandua-server" --host 0.0.0.0 --port $port --from-app >/dev/null 2>log &
  child=\$!
  wait "\$child"
  sleep 5 &
  child=\$!
  wait "\$child"
done
END
  chmod 700 "$programs/keep"
  { without_line; printf '@reboot "$HOME/.local/lib/mandua-server/keep" %s\n' "$mark"; } |
    crontab - 2>/dev/null || return 1
  start_it
}
# Says how it went.
set_it_going() {
  forget_line
  if as_service; then
    say kept service
  elif with_cron; then
    say kept cron
  else
    say problem keep
    return 1
  fi
  tries=50
  until listens "$port"; do
    tries=$((tries - 1))
    if [ "$tries" = 0 ]; then
      say problem start
      said=$(cat "$programs/log" 2>/dev/null || journalctl --user -q -n 5 -o cat -u "$unit" 2>/dev/null)
      say said "$(printf '%s' "$said" | grep mandua-server: | tail -n 1)"
      return 1
    fi
    sleep 0.2
  done
  say running yes
}
)sh";

/** @brief Puts what was copied in place and starts it, as new or in place of
 * one that nobody used. After kKeeping. */
inline constexpr const char* kBegin = R"sh(
umask 077
stop_it
if has_data; then
  # Somebody may have begun to use it a moment ago.
  if ! is_waiting; then
    start_it
    say problem taken
    exit
  fi
  if is_ours; then
    # A copy of a moment ago, that nobody used.
    rm -f "$data"/server.sqlite "$data"/server.sqlite-wal "$data"/server.sqlite-shm
  else
    aside=$data-before-$(date +%Y%m%d-%H%M%S)
    if [ -e "$aside" ] || ! mv "$data" "$aside"; then
      say problem write
      exit
    fi
  fi
fi
if [ -e "$programs.new/mandua-server" ]; then
  chmod 700 "$programs.new/mandua-server"
  # Without arguments it only says how it is used.
  said=$("$programs.new/mandua-server" 2>&1)
  if [ $? != 2 ]; then
    say problem run
    say said "$(printf '%s' "$said" | tail -n 1)"
    exit
  fi
  rm -rf "$programs"
  mv "$programs.new" "$programs" || { say problem write; exit; }
fi
mkdir -p "$data" && printf '%s\n' "$run" >"$data/waiting" || { say problem write; exit; }
if ! said=$("$programs/mandua-server" "$data" restore "$programs/copy" 2>&1); then
  say problem data
  say said "$(printf '%s' "$said" | tail -n 1)"
  exit
fi
rm -f "$programs/copy"

set_it_going
)sh";

/** @brief Looks for one that the app set up, and changes nothing but for what
 * comes next. */
inline constexpr const char* kFind = R"sh(
say system "$(uname -s)"
say libc "$(getconf GNU_LIBC_VERSION 2>/dev/null)"
say address "$(echo "${SSH_CONNECTION:-}" | cut -d' ' -f3)"
if [ -x "$programs/mandua-server" ] && has_data; then
  say installed yes
  umask 077
  mkdir -p "$programs.new/lib" && say ready yes
fi
)sh";

/** @brief Puts what was copied in place of the program that is there, with a
 * copy of its data first, and goes back if it does not start. After
 * kKeeping. */
inline constexpr const char* kRenew = R"sh(
# Nothing stops it halfway.
trap '' HUP INT TERM PIPE
umask 077
copy=$data-before-update
chmod 700 "$programs.new/mandua-server"
said=$("$programs.new/mandua-server" 2>&1)
if [ $? != 2 ]; then
  say problem run
  say said "$(printf '%s' "$said" | tail -n 1)"
  rm -rf "$programs.new"
  exit
fi
stop_it
tries=50
while listens "$port" && [ "$tries" -gt 0 ]; do
  tries=$((tries - 1))
  sleep 0.2
done
if listens "$port"; then
  say problem busy
  rm -rf "$programs.new"
  start_it
  exit
fi
rm -rf "$copy.new"
if ! cp -a "$data" "$copy.new"; then
  say problem space
  rm -rf "$copy.new" "$programs.new"
  start_it
  exit
fi
rm -rf "$copy"
mv "$copy.new" "$copy"
if [ -e "$programs/lingers" ]; then : >"$programs.new/lingers"; fi
if [ -e "$units/$unit" ]; then cp "$units/$unit" "$programs/unit"; fi
rm -rf "$programs.old"
if ! mv "$programs" "$programs.old"; then
  say problem write
  rm -rf "$programs.new"
  start_it
  exit
fi
if mv "$programs.new" "$programs" && set_it_going; then
  rm -rf "$programs.old"
  exit
fi
# It never answered, so no device wrote anything in it.
stop_it
aside=$data-not-updated-$(date +%Y%m%d-%H%M%S)
if [ ! -e "$aside" ] && mv "$data" "$aside"; then cp -a "$copy" "$data"; fi
rm -rf "$programs"
mv "$programs.old" "$programs"
if [ -e "$programs/unit" ]; then
  cp "$programs/unit" "$units/$unit"
  systemctl --user daemon-reload
fi
start_it
say back yes
)sh";

/** @brief Takes away what was copied for an update that did not begin. */
inline constexpr const char* kTidy = R"sh(
rm -rf "$programs.new"
)sh";

/** @brief Takes away what this try left, unless somebody uses it. */
inline constexpr const char* kTakeAway = R"sh(
rm -rf "$programs.new"
if is_ours; then
  stop_it
  # It may have been used until a moment ago.
  if ! is_ours; then
    start_it
    exit
  fi
  if [ -e "$units/$unit" ]; then
    systemctl --user disable "$unit" >/dev/null 2>&1
    rm -f "$units/$unit"
    systemctl --user daemon-reload
  fi
  if [ -e "$programs/lingers" ]; then loginctl --no-ask-password disable-linger; fi
  forget_line
  rm -rf "$programs" "$data"
fi
)sh";

}  // namespace mandua::sync
