// Passes for the ssh of Windows in ssh_windows_test.cc: asks for the password
// as it does, and says what it got.
#include <fcntl.h>
#include <io.h>
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>

int main(int count, char** words) {
  _setmode(_fileno(stdin), _O_BINARY);
  _setmode(_fileno(stdout), _O_BINARY);
  const std::string command = words[count - 1];
  const std::string host = words[count - 2];
  if (const char* program = std::getenv("SSH_ASKPASS")) {
    std::string password;
    // Twice, as with two ways of asking.
    for (int i = 0; i < 2; ++i) {
      password.clear();
      FILE* asked = _popen(("\"" + std::string(program) + "\"").c_str(), "rb");
      for (int c = 0; asked != nullptr && (c = std::fgetc(asked)) != EOF;) {
        password += static_cast<char>(c);
      }
      if (asked != nullptr) _pclose(asked);
    }
    if (password != "river \xc3\xb1 stone\n") {
      std::fputs("ana@192.0.2.50: Permission denied (password).\n", stderr);
      return 255;
    }
  }
  if (host == "silent.example.org") Sleep(60000);
  if (host == "other.example.org") {
    std::fputs("Host key verification failed.\n", stderr);
    return 255;
  }
  std::size_t read = 0;
  std::string text;
  char piece[4096];
  while ((read = std::fread(piece, 1, sizeof(piece), stdin)) > 0) {
    text.append(piece, read);
  }
  std::printf("%s|%zu|%s", command.c_str(), text.size(),
              text.substr(0, 20).c_str());
  return 7;
}
