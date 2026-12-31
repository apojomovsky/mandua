// Starting with the session on Windows.

#include <wx/stdpaths.h>

#include <stdexcept>
#include <string>

#include "mandua/language.h"

#include "desktop/login.h"

// Last, as it calls macros what others use as names.
#include <windows.h>

namespace mandua::gui {
namespace {

constexpr wchar_t kRun[] = LR"(Software\Microsoft\Windows\CurrentVersion\Run)";
// Where the Task Manager writes what was turned off there.
constexpr wchar_t kApproved[] =
    LR"(Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run)";
constexpr wchar_t kValue[] = L"Mandua";

}  // namespace

bool CanStartAtLogin() {
  return true;
}

bool StartsAtLogin() {
  if (RegGetValueW(HKEY_CURRENT_USER, kRun, kValue, RRF_RT_REG_SZ, nullptr,
                   nullptr, nullptr) != ERROR_SUCCESS) {
    return false;
  }
  BYTE state[12] = {};
  DWORD size = sizeof state;
  // An odd one is off. Without any, nobody touched it.
  return RegGetValueW(HKEY_CURRENT_USER, kApproved, kValue, RRF_RT_REG_BINARY,
                      nullptr, state, &size) != ERROR_SUCCESS ||
         size == 0 || state[0] % 2 == 0;
}

void StartAtLogin(bool on) {
  LSTATUS result = ERROR_SUCCESS;
  if (on) {
    const std::wstring command =
        L"\"" + wxStandardPaths::Get().GetExecutablePath().ToStdWstring() +
        L"\" --hidden";
    result = RegSetKeyValueW(
        HKEY_CURRENT_USER, kRun, kValue, REG_SZ, command.c_str(),
        static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
  } else {
    result = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRun, kValue);
    if (result == ERROR_FILE_NOT_FOUND) result = ERROR_SUCCESS;
  }
  if (result != ERROR_SUCCESS) {
    throw std::runtime_error(
        Tr("Windows does not let Mandu'a change what starts with it"));
  }
  RegDeleteKeyValueW(HKEY_CURRENT_USER, kApproved, kValue);
}

}  // namespace mandua::gui
