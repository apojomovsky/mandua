// Starting with the session on Linux.

#include "desktop/login.h"

#include "remind/background.h"

namespace mandua::gui {
namespace {

constexpr const char* kEntry = "mandua";

}  // namespace

bool CanStartAtLogin() {
  return remind::CanStartWithSession();
}

bool StartsAtLogin() {
  return remind::StartsWithSession(kEntry);
}

void StartAtLogin(bool on) {
  if (!on) return remind::DoNotStartWithSession(kEntry);
  auto command = remind::DesktopCommand();
  command.push_back("--hidden");
  remind::StartWithSession(kEntry, "Mandu'a", command);
}

}  // namespace mandua::gui
