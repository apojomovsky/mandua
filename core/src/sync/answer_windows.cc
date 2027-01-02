// mandua-answer: gives ssh the password that the app keeps in a pipe. See Keep
// in ssh_run.h.
#include <windows.h>

#include <array>

int main() {
  std::array<wchar_t, 256> name = {};
  const DWORD size = GetEnvironmentVariableW(L"MANDUA_ANSWER", name.data(),
                                             static_cast<DWORD>(name.size()));
  if (size == 0 || size >= name.size()) return 1;
  // The app may still be with whoever asked before.
  if (WaitNamedPipeW(name.data(), 5000) == 0) return 1;
  // It learns nothing about who asks but who it is.
  HANDLE pipe =
      CreateFileW(name.data(), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
                  SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
  if (pipe == INVALID_HANDLE_VALUE) return 1;
  std::array<char, 1024> text = {};
  DWORD got = 0;
  const bool read = ReadFile(pipe, text.data(), static_cast<DWORD>(text.size()),
                             &got, nullptr) != 0;
  DWORD went = 0;
  const bool told = read && WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),
                                      text.data(), got, &went, nullptr) != 0;
  SecureZeroMemory(text.data(), text.size());
  CloseHandle(pipe);
  return told ? 0 : 1;
}
