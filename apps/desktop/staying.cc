// The app goes on without its window, so that other devices can reach it.

#include "mandua/language.h"
#include "mandua/settings.h"
#include "mandua/sync/auto_sync.h"
#include "mandua/sync/status.h"

#include "desktop/language.h"
#include "desktop/login.h"
#include "desktop/main_frame.h"
#include "desktop/question.h"
#include "desktop/tray.h"

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

namespace mandua::gui {

void MainFrame::QuitCommand() {
  quitting_ = true;
  // Unless something could not be saved, and that made the user stay.
  if (!Close()) quitting_ = false;
}

bool MainFrame::Stays() {
  if (quitting_) return false;
  // Whoever has it start with the session wants it there.
  if (StartsAtLogin()) return true;
  if (server_.empty() || !settings_.stay_open) return false;
  if (settings_.told_stays) return true;
  Question::Words words{
      Tr("Keep Mandu'a running?"),
      Tr("Your other devices stay up to date with this computer while it "
         "runs, also with its window closed. To see it again, use its "
         "icon beside those of the system, or open it as always. You can "
         "change this in the settings."),
      Tr("Keep Running"), Tr("Quit")};
  if (CanStartAtLogin()) words.also = Tr("Start when I log in");
  Question question(this, Tr("Closing the window"), words, /*harmless=*/true);
  const bool stays = question.Ask();
  if (stays && question.Also()) {
    Guard([] {
      StartAtLogin(true);
    });
  }
  settings_.told_stays = true;
  settings_.stay_open = stays;
  SaveSettings(root_, settings_);
  return stays;
}

void MainFrame::StayHidden() {
  Hide();
  tray_ = std::make_unique<Tray>(Tray::Handlers{[this] {
                                                  ComeBack("");
                                                },
                                                [this] {
                                                  QuitCommand();
                                                }},
                                 StateForTray());
}

void MainFrame::ComeBack([[maybe_unused]] const std::string& token) {
#ifdef __WXGTK__
  auto* window = GTK_WINDOW(GetHandle());
  // Without what the desktop gave, it may not let the window come forward.
  if (!token.empty()) gtk_window_set_startup_id(window, token.c_str());
#endif
  if (!IsShown()) Show();
  if (IsIconized()) Iconize(false);
#ifdef __WXGTK__
  gtk_window_present(window);
#else
  Raise();
#endif
  tray_.reset();
}

std::string MainFrame::StateForTray() const {
  return sync::StatusLabel(connection_, settings_.auto_sync,
                           std::chrono::system_clock::now());
}

void MainFrame::TellTray() {
  if (tray_) tray_->Tell(StateForTray());
}

}  // namespace mandua::gui
