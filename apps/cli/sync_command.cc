#include "cli/sync_command.h"

#include <cstdlib>
#include <iostream>
#include <optional>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

#include "mandua/language.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/http.h"
#include "mandua/sync/joiner.h"
#include "mandua/sync/sync.h"
#include "mandua/text.h"

namespace mandua {
namespace {

// Keeps typed secrets off the screen while it lives.
class HiddenInput {
 public:
#ifdef _WIN32
  HiddenInput() : console_(GetStdHandle(STD_INPUT_HANDLE)) {
    if (GetConsoleMode(console_, &mode_)) {
      SetConsoleMode(console_, mode_ & ~ENABLE_ECHO_INPUT);
    }
  }
  ~HiddenInput() { SetConsoleMode(console_, mode_); }

 private:
  HANDLE console_;
  DWORD mode_ = 0;
#else
  HiddenInput() : terminal_(tcgetattr(STDIN_FILENO, &saved_) == 0) {
    if (!terminal_) return;
    termios hidden = saved_;
    hidden.c_lflag &= ~static_cast<tcflag_t>(ECHO);
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &hidden);
  }
  ~HiddenInput() {
    if (terminal_) tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_);
  }

 private:
  termios saved_{};
  bool terminal_;
#endif
};

std::string Secret(const char* variable, const std::string& prompt) {
  if (variable != nullptr) {
    if (const char* value = std::getenv(variable)) return value;
  }
  std::cerr << prompt << ": ";
  std::string value;
  {
    const HiddenInput hidden;
    if (!std::getline(std::cin, value)) {
      throw std::runtime_error(Tr("Nothing was given for: {0}", prompt));
    }
  }
  std::cerr << '\n';
  return value;
}

// Whether somebody can answer, rather than variables or a file.
bool Interactive() {
#ifdef _WIN32
  return false;
#else
  return std::getenv("MANDUA_PASSPHRASE") == nullptr &&
         isatty(STDIN_FILENO) != 0;
#endif
}

void ShowRecovery(const std::string& key) {
  std::cout << Tr("Recovery key, shown only now. Keep it somewhere safe:")
            << "\n  " << key << std::endl;
  if (Interactive()) {
    std::cerr << Tr("Press Enter once you have saved it.") << ' ';
    std::string line;
    std::getline(std::cin, line);
  }
}

// Returns a recovery key to show, if there is a new one.
std::string Join(sync::Joiner& joiner) {
  if (joiner.HasVault()) {
    // Only the address or the code changed.
    if (joiner.Enter()) return {};
    for (int left = Interactive() ? 2 : 0;; --left) {
      const auto secret =
          Secret("MANDUA_PASSPHRASE", Tr("Passphrase or recovery key"));
      try {
        joiner.Unlock(secret);
        return {};
      } catch (const sync::Unreachable&) {
        throw;
      } catch (const std::exception& error) {
        if (left == 0) throw;
        std::cerr << error.what() << ". " << Tr("Try again.") << '\n';
      }
    }
  }
  std::cerr
      << Tr("Your always-on device is new. Choose a passphrase: it encrypts "
            "your notes, and your other devices will ask for it.")
      << '\n';
  const auto passphrase = Secret("MANDUA_PASSPHRASE", Tr("Passphrase"));
  if (std::getenv("MANDUA_PASSPHRASE") == nullptr &&
      Secret(nullptr, Tr("Passphrase again")) != passphrase) {
    throw std::runtime_error(Tr("The passphrases differ"));
  }
  return joiner.Create(passphrase);
}

void Print(const std::string& what, const std::vector<std::string>& paths) {
  constexpr std::size_t column = 11;
  const auto used = CountCharacters(what);
  const std::string gap(used < column ? column - used : 1, ' ');
  for (const auto& path : paths) std::cout << what << gap << path << '\n';
}

}  // namespace

int SyncCommand(const std::filesystem::path& root,
                const std::vector<std::string>& arguments) {
  const bool setup = !arguments.empty();
  if (setup && (arguments[0] != "setup" || arguments.size() > 3 ||
                (arguments.size() == 3 && arguments[2] != "--allow-http"))) {
    std::cerr << "mandua <notes> sync\n"
                 "mandua <notes> sync setup\n"
                 "mandua <notes> sync setup <url> [--allow-http]\n"
              << Tr("Setting up asks for the connection code of the server, or "
                    "for its token if a URL is given.")
              << '\n';
    return 2;
  }
  std::filesystem::create_directories(root);
  std::unique_ptr<sync::HomeServer> served;
  std::unique_ptr<sync::Remote> remote;
  std::optional<sync::DeviceConfig> config;
  if (setup) {
    sync::ServerAccess server;
    const auto known = std::getenv("MANDUA_CODE") == nullptr
                           ? sync::NeedsPassphrase(root)
                           : std::nullopt;
    if (arguments.size() == 1 && known) {
      server = *known;
    } else if (arguments.size() == 1) {
      server = sync::ParseConnectionCode(
          Secret("MANDUA_CODE", Tr("Connection code")));
    } else {
      server = {arguments[1], Secret("MANDUA_TOKEN", Tr("Server token")),
                arguments.size() == 3};
    }
    std::string recovery;
    auto joiner = std::make_unique<sync::Joiner>(root, server);
    try {
      recovery = Join(*joiner);
    } catch (const std::exception& error) {
      // It was removed or forgotten before the update, or the server is
      // another: that takes a code.
      const bool takes_code =
          dynamic_cast<const sync::Refused*>(&error) != nullptr ||
          dynamic_cast<const sync::Stranger*>(&error) != nullptr;
      if (!takes_code || arguments.size() != 1 || !known || !Interactive()) {
        throw;
      }
      std::cerr << error.what() << '\n';
      joiner = std::make_unique<sync::Joiner>(
          root, sync::ParseConnectionCode(
                    Secret("MANDUA_CODE", Tr("Connection code"))));
      recovery = Join(*joiner);
    }
    // Shown first, as nothing else can recover it.
    if (!recovery.empty()) ShowRecovery(recovery);
    joiner->Save();
    config = sync::LoadConfig(root);
    if (!config) throw std::runtime_error(Tr("Synchronization is not set up"));
    remote = sync::Connect(config->server);
  } else {
    config = sync::LoadConfig(root);
    if (!config) {
      std::cerr << Tr("These notes are not connected to an always-on device "
                      "yet. To do "
                      "it: mandua connect")
                << '\n';
      return 1;
    }
    // This computer may be the one that serves them, with no app open.
    served = sync::HomeServer::Resume(root);
    remote = sync::Connect(config->server);
  }
  sync::Report report;
  try {
    report = sync::Synchronize(root, *remote, config->key);
  } catch (const sync::Outdated& error) {
    std::cerr << error.what() << ". " << Tr("To do it: mandua connect") << '\n';
    return 1;
  }
  Print(Tr("sent"), report.uploaded);
  Print(Tr("received"), report.downloaded);
  Print(Tr("merged"), report.merged);
  Print(Tr("trashed"), report.trashed);
  Print(Tr("conflict"), report.conflicts);
  std::vector<std::string> left;
  for (const auto& file : report.pending) left.push_back(InALine(file));
  Print(Tr("not synchronized"), left);
  std::cout << Tr("Sent {0}, received {1}, conflicts {2}, pending {3}.",
                  report.uploaded.size(), report.downloaded.size(),
                  report.conflicts.size(), report.pending.size())
            << '\n';
  return report.pending.empty() ? 0 : 1;
}

}  // namespace mandua
