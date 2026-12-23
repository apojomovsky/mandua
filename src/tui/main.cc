#include <termios.h>
#include <unistd.h>

#include <cstdint>
#include <exception>
#include <iostream>
#include <mutex>
#include <string>
#include <string_view>

#include <ftxui/component/screen_interactive.hpp>

#include "mandua/settings.h"
#include "mandua/sync/auto_sync.h"
#include "tui/tui.h"

namespace {

// Written by the synchronization thread and read while drawing.
class SyncLabel {
 public:
  void Set(const mandua::sync::AutoStatus& status) {
    using mandua::sync::AutoState;
    std::string text;
    if (status.state == AutoState::kSyncing) {
      text = "Syncing…";
    } else if (status.state == AutoState::kFailed) {
      text = "Sync failed: " + status.error;
    } else if (status.state == AutoState::kIdle) {
      const auto pending = status.report.pending.size();
      text = pending ? "Synced, " + std::to_string(pending) + " pending"
                     : "Synced";
    }
    const std::lock_guard lock(mutex_);
    text_ = std::move(text);
  }

  std::string Get() {
    const std::lock_guard lock(mutex_);
    return text_;
  }

 private:
  std::mutex mutex_;
  std::string text_;
};

constexpr std::string_view kBase64 =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

// Asks the terminal to put text on the clipboard (OSC 52), which also works
// from a container or another machine. A terminal may be set up to refuse.
void Copy(const std::string& text) {
  std::string encoded;
  for (std::size_t i = 0; i < text.size(); i += 3) {
    std::uint32_t bits = 0;
    for (std::size_t j = 0; j < 3; ++j) {
      bits <<= 8;
      if (i + j < text.size()) bits |= static_cast<unsigned char>(text[i + j]);
    }
    for (std::size_t j = 0; j < 4; ++j) {
      encoded +=
          i + j > text.size() ? '=' : kBase64[(bits >> (18 - 6 * j)) & 63];
    }
  }
  std::cout << "\x1b]52;c;" << encoded << '\a' << std::flush;
}

// Lets Ctrl+S and Ctrl+Q reach the application instead of pausing output.
class NoFlowControl {
 public:
  NoFlowControl() : active_(tcgetattr(STDIN_FILENO, &saved_) == 0) {
    if (!active_) return;
    termios raw = saved_;
    raw.c_iflag &= ~static_cast<tcflag_t>(IXON);
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
  }
  ~NoFlowControl() {
    if (active_) tcsetattr(STDIN_FILENO, TCSANOW, &saved_);
  }
  NoFlowControl(const NoFlowControl&) = delete;
  NoFlowControl& operator=(const NoFlowControl&) = delete;

 private:
  termios saved_{};
  bool active_;
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "Usage: mandua-tui <notes-directory>\n";
    return 2;
  }
  if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
    std::cerr << "mandua-tui: an interactive terminal is required\n";
    return 2;
  }
  try {
    mandua::Workspace workspace(argv[1]);
    const NoFlowControl no_flow_control;
    auto screen = ftxui::ScreenInteractive::Fullscreen();
    screen.TrackMouse(false);
    screen.ForceHandleCtrlC(false);
    screen.ForceHandleCtrlZ(false);
    SyncLabel label;
    // Destroyed before the screen it posts to.
    mandua::sync::AutoSync sync(
        mandua::sync::DeviceJob(argv[1]),
        [&](const mandua::sync::AutoStatus& status) {
          label.Set(status);
          if (mandua::sync::ChangedLocalFiles(status.report)) {
            screen.PostEvent(mandua::NotesChangedEvent());
          } else {
            screen.PostEvent(ftxui::Event::Custom);
          }
        },
        mandua::LoadSettings(argv[1]).auto_sync);
    workspace.OnChange([&sync] {
      sync.Changed();
    });
    screen.Loop(mandua::MakeTui(workspace, screen.ExitLoopClosure(),
                                {[&label] {
                                   return label.Get();
                                 },
                                 [&sync] {
                                   sync.Request();
                                 }},
                                Copy));
    workspace.OnChange({});
  } catch (const std::exception& error) {
    std::cerr << "mandua-tui: " << error.what() << '\n';
    return 1;
  }
  return 0;
}
