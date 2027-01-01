#!/bin/sh
# Installs the app on Windows, over itself too, and removes it. It runs on Windows, or in Wine
# with WINE=wine. It changes the programs of whoever runs it: only for a computer of tests.
# Usage: windows_installer.sh <installer.exe>
set -eu

installer=$1
wine=${WINE:-}
key='HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\Mandua'
fail() { echo "installer test: $1" >&2; exit 1; }
# Wine gives paths of Windows; a shell on Windows has its own form of them.
folder_of() {
  path=$($wine cmd.exe //c "echo %$1%" 2>/dev/null | tr -d '\r')
  case $path in *%*) path=$($wine cmd.exe /c "echo %$1%" 2>/dev/null | tr -d '\r') ;; esac
  if [ -n "$wine" ]; then winepath -u "$path"; else cygpath -u "$path"; fi
}
runs='HKCU\Software\Microsoft\Windows\CurrentVersion\Run'
starts() { MSYS_NO_PATHCONV=1 $wine reg query "$runs" /v Mandua >/dev/null 2>&1; }
app_key='HKCU\Software\Classes\AppUserModelId\apojomovsky.Mandua'
introduced() { MSYS_NO_PATHCONV=1 $wine reg query "$app_key" >/dev/null 2>&1; }
registered() { MSYS_NO_PATHCONV=1 $wine reg query "$key" >/dev/null 2>&1; }
run() { MSYS_NO_PATHCONV=1 $wine "$@"; }
# The uninstaller goes on after it returns, from a copy of itself.
eventually() {
  for _ in $(seq 60); do if "$@"; then return; fi; sleep 0.5; done
  fail "never: $*"
}
absent() { [ ! -e "$1" ]; }

app=$(folder_of LOCALAPPDATA)/Programs/Mandua
menu="$(folder_of APPDATA)/Microsoft/Windows/Start Menu/Programs/Mandu'a.lnk"
absent "$app" || fail "it is installed already"

run "$installer" /S || fail "it does not install"
[ -f "$app/mandua-gui.exe" ] || fail "the program is not there"
[ -f "$app/merman_ffi.dll" ] || fail "the diagrams are not there"
[ -f "$app/licences/mandua.txt" ] || fail "the licences are not there"
[ -f "$menu" ] || fail "it is not in the start menu"
registered || fail "it is not among the installed apps"

# A newer one leaves what is not its own, and takes away what is no longer used.
echo mine >"$app/mine.txt"
echo old >"$app/fonts/old.ttf"
run "$installer" /S || fail "it does not install over itself"
[ -f "$app/mine.txt" ] || fail "it erased a file that is not its own"
absent "$app/fonts/old.ttf" || fail "it left a font of the older one"

# With the app open, nothing changes.
mkdir -p "$app/notes"
echo "# Kept" >"$app/notes/Kept.md"
run "$app/mandua-gui.exe" "$(if [ -n "$wine" ]; then winepath -w "$app/notes"; else cygpath -w "$app/notes"; fi)" &
sleep 8
echo old >"$app/fonts/old.ttf"
if run "$installer" /S; then fail "it installed over the open app"; fi
[ -f "$app/fonts/old.ttf" ] || fail "it changed the open app"
if [ -n "$wine" ]; then wineserver -k; else MSYS_NO_PATHCONV=1 taskkill /F /IM mandua-gui.exe >/dev/null; fi
sleep 2

# As the app does when it is to start with the session.
MSYS_NO_PATHCONV=1 $wine reg add "$runs" /v Mandua /d "$app/mandua-gui.exe" /f >/dev/null
starts || fail "it does not start with the session"
introduced || fail "Windows does not know who reminds"
run "$app/uninstall.exe" /S || fail "it cannot be removed"
eventually absent "$app/mandua-gui.exe"
eventually absent "$app/uninstall.exe"
eventually absent "$menu"
if starts; then fail "it still starts with the session"; fi
if introduced; then fail "Windows still knows who reminds"; fi
absent "$app/mandua.png" || fail "it left its picture"
if registered; then fail "it is still among the installed apps"; fi
[ -f "$app/mine.txt" ] || fail "removing it erased another file"
[ -f "$app/notes/Kept.md" ] || fail "removing it erased notes"
echo "installer test passed"
