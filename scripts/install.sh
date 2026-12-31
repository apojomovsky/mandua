#!/bin/sh
# Installs the program for this user, or removes it. Never touches notes.
# Usage: install.sh [uninstall], as part of a download or of the installed program
#        install.sh install <stage> <prefix> | install.sh uninstall <prefix>
set -eu

fail() {
  echo "$1" >&2
  exit 1
}

here=$(cd "$(dirname "$0")" && pwd)
case $# in
  0) set -- install "$here" "$HOME/.local" ;;
  1) set -- "$1" "$HOME/.local" ;;
esac
action=$1
case $action in install | uninstall) ;; *) fail "Usage: install.sh [uninstall]" ;; esac
if [ "$action" = install ]; then
  stage=$2
  shift
fi
prefix=$2
case $prefix in /*) ;; *) fail "PREFIX has to be a whole path." ;; esac
program=$prefix/lib/mandua
link=$prefix/bin/mandua
entry=$prefix/share/applications/mandua.desktop
icon=$prefix/share/icons/hicolor/scalable/apps/mandua.svg
reminding=${XDG_CONFIG_HOME:-$HOME/.config}/autostart/mandua-remind.desktop
starting=${XDG_CONFIG_HOME:-$HOME/.config}/autostart/mandua.desktop

ours() {
  [ -L "$link" ] && [ "$(readlink "$link")" = "$program/mandua" ]
}
if [ -e "$link" ] || [ -L "$link" ]; then
  ours || fail "There is another $link, which this did not install. Nothing was changed."
fi
if [ -e "$program" ] && [ ! -f "$program/scripts/agent.sh" ]; then
  fail "There is another $program, which this did not install. Nothing was changed."
fi

if [ "$action" = uninstall ]; then
  [ -e "$program" ] || fail "Mandu'a is not installed in $prefix."
  # The reminders of this program, and not those of another one.
  if grep -qsF "$program/" "$reminding"; then
    "$program/mandua-remind" off >/dev/null 2>&1 || rm -f -- "$reminding"
  fi
  if grep -qsF "$program/" "$starting"; then rm -f -- "$starting"; fi
  rm -rf -- "$program"
  rm -f -- "$link" "$entry" "$icon"
  echo "Removed Mandu'a. Your notes, preferences and connection are still there."
  echo "If an AI agent used it: claude mcp remove --scope user mandua"
  exit
fi

[ -f "$stage/mandua-gui" ] || fail "The program is not in $stage."
[ "$stage" != "$program" ] || fail "This one is installed already."
[ "$(uname -m)" = x86_64 ] || fail "Mandu'a only runs on x86_64 for now."
version=$(getconf GNU_LIBC_VERSION 2>/dev/null | cut -d' ' -f2)
[ "$(printf '2.38\n%s\n' "${version:-0}" | sort -V | head -n 1)" = 2.38 ] ||
  fail "Mandu'a needs a newer Linux: glibc 2.38, and this one has ${version:-none}."

# The new one replaces the other at once, also while it runs.
mkdir -p "$prefix/lib" "$prefix/bin" "$(dirname "$entry")" "$(dirname "$icon")"
rm -rf -- "$program.new" "$program.old"
cp -R "$stage" "$program.new"
[ ! -e "$program" ] || mv "$program" "$program.old"
mv "$program.new" "$program"
rm -rf -- "$program.old"
ours || ln -s "$program/mandua" "$link"
cp "$program/icon.svg" "$icon"
cat >"$entry" <<END
[Desktop Entry]
Type=Application
Name=Mandu'a
Comment=Your second brain
Exec="$program/mandua-gui"
Icon=$icon
Categories=Office;
StartupWMClass=mandua-gui
Terminal=false
END

"$link" version >/dev/null || fail "It was installed, but does not start."
echo "Installed $("$link" version)."
# The new one takes the place of the one that runs.
if grep -qsF "$program/" "$reminding"; then
  "$program/mandua-remind" on >/dev/null 2>&1 || true
fi
echo
missing=$(ldd "$program/mandua-gui" | sed -n 's/^[[:space:]]*\([^ ]*\) => not found.*/\1/p')
if [ -n "$missing" ]; then
  echo "The desktop app lacks some libraries of this system:" $missing
  echo "They usually come with GTK 3: sudo apt install libgtk-3-0t64, or gtk3 elsewhere"
  echo
fi
echo "Open Mandu'a from the applications menu, or run: mandua"
echo "Your notes: $("$link" folder)"
echo "To see how everything is: mandua status"
echo "To remove it: $program/install.sh uninstall"
case :$PATH: in
  *":$prefix/bin:"*) ;;
  *)
    echo
    echo "Your terminal does not look in $prefix/bin yet. Log in again, or add it to PATH."
    ;;
esac
