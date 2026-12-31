#include <termios.h>
#include <unistd.h>

#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/notes_folder.h"
#include "mandua/places.h"
#include "mandua/settings.h"
#include "mandua/sync/auto_sync.h"
#include "mandua/sync/status.h"
#include "mandua/trash_period.h"

#include "terminal/colours.h"
#include "terminal/frames.h"
#include "terminal/tui.h"

namespace {

constexpr int kClockPause = 10000;

// Written by the synchronization thread and read while drawing.
class SyncLabel {
 public:
  void Set(const mandua::sync::AutoStatus& status) {
    const std::lock_guard lock(mutex_);
    auto message = news_.Read(status);
    if (!message.text.empty()) message_.text = std::move(message.text);
    if (!message.notice.empty()) message_.notice = std::move(message.notice);
    std::move(message.removals.begin(), message.removals.end(),
              std::back_inserter(message_.removals));
    status_ = status;
  }

  void Ask() {
    const std::lock_guard lock(mutex_);
    news_.Ask();
  }

  void SetAutomatic(bool automatic) {
    const std::lock_guard lock(mutex_);
    automatic_ = automatic;
  }

  mandua::sync::SyncMessage Take() {
    const std::lock_guard lock(mutex_);
    return std::exchange(message_, {});
  }

  mandua::sync::AutoStatus Status() {
    const std::lock_guard lock(mutex_);
    return status_;
  }

  std::string Get() {
    const std::lock_guard lock(mutex_);
    return StatusLabel(status_, automatic_, std::chrono::system_clock::now());
  }

 private:
  std::mutex mutex_;
  bool automatic_ = true;
  mandua::sync::SyncNews news_;
  mandua::sync::SyncMessage message_;
  mandua::sync::AutoStatus status_;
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

// Runs an action once nothing has asked for it again for a while.
class Later {
 public:
  explicit Later(std::function<void()> action)
      : action_(std::move(action)), thread_([this] {
          Run();
        }) {}
  ~Later() {
    {
      const std::lock_guard lock(mutex_);
      stopping_ = true;
    }
    wake_.notify_one();
    thread_.join();
  }
  Later(const Later&) = delete;
  Later& operator=(const Later&) = delete;

  void Start(int milliseconds) {
    {
      const std::lock_guard lock(mutex_);
      due_ = Clock::now() + std::chrono::milliseconds(milliseconds);
    }
    wake_.notify_one();
  }

 private:
  using Clock = std::chrono::steady_clock;

  void Run() {
    std::unique_lock lock(mutex_);
    while (!stopping_) {
      if (!due_) {
        wake_.wait(lock);
      } else if (Clock::now() < *due_) {
        const auto due = *due_;
        wake_.wait_until(lock, due);
      } else {
        due_.reset();
        lock.unlock();
        action_();
        lock.lock();
      }
    }
  }

  std::function<void()> action_;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::optional<Clock::time_point> due_;
  bool stopping_ = false;
  // Last, so that it starts once everything it uses exists.
  std::thread thread_;
};

// Makes the terminal mark what is pasted, so that it is not taken for keys.
class BracketedPaste {
 public:
  BracketedPaste() { std::cout << "\x1b[?2004h" << std::flush; }
  ~BracketedPaste() { std::cout << "\x1b[?2004l" << std::flush; }
  BracketedPaste(const BracketedPaste&) = delete;
  BracketedPaste& operator=(const BracketedPaste&) = delete;
};

// Asks the terminal for clicks, drags and the wheel. Moving without a button
// is left out, as every event draws the screen again.
class MouseTracking {
 public:
  MouseTracking() = default;
  ~MouseTracking() { Set(false); }
  MouseTracking(const MouseTracking&) = delete;
  MouseTracking& operator=(const MouseTracking&) = delete;

  void Set(bool on) {
    if (on == on_) return;
    on_ = on;
    std::cout << (on ? "\x1b[?1002h\x1b[?1006h" : "\x1b[?1006l\x1b[?1002l")
              << std::flush;
  }

 private:
  bool on_ = false;
};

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

// Knows that the terminal had another size, also if it is the same again: what
// it shows may not be.
class Resizes {
 public:
  // FTXUI listens as well, once it starts, so this waits for its first event.
  bool Take() {
    if (!std::exchange(listening_, true)) {
      before = std::signal(SIGWINCH, [](int signal) {
        resized = 1;
        if (before != SIG_DFL && before != SIG_IGN && before != SIG_ERR) {
          before(signal);
        }
      });
    }
    return std::exchange(resized, 0) != 0;
  }

 private:
  static inline volatile std::sig_atomic_t resized = 0;
  static inline void (*before)(int) = SIG_DFL;
  bool listening_ = false;
};

// Shows the notes of a folder until the user quits. Returns another folder, if
// that is what the user wants to see.
std::optional<std::filesystem::path> Run(const std::filesystem::path& root) {
  mandua::Workspace workspace(root);
  const NoFlowControl no_flow_control;
  mandua::UsePalette(mandua::FindPalette());
  auto screen = ftxui::ScreenInteractive::Fullscreen();
  screen.TrackMouse(false);
  screen.ForceHandleCtrlC(false);
  screen.ForceHandleCtrlZ(false);
  const BracketedPaste bracketed_paste;
  MouseTracking mouse;
  SyncLabel label;
  // Destroyed before the screen it posts to, as is the synchronization.
  Later autosave([&screen] {
    screen.PostEvent(mandua::AutosaveEvent());
  });
  // Keeps up how long ago the last synchronization was.
  mandua::DailyTrashCheck trash(root);
  mandua::KeepNotesFolder(root);
  Later clock([&screen, &clock, &trash, &root] {
    trash.Tick();
    // The first note may be from a moment ago.
    mandua::KeepNotesFolder(root);
    screen.PostEvent(ftxui::Event::Custom);
    clock.Start(kClockPause);
  });
  clock.Start(kClockPause);
  mandua::AdoptSettings(root);
  mandua::Speak(mandua::LoadSettings(root).language);
  const bool automatic = mandua::LoadSettings(root).auto_sync;
  label.SetAutomatic(automatic);
  if (!mandua::sync::DeviceJob(root).ready()) {
    mandua::sync::AutoStatus local;
    local.finished = true;
    label.Set(local);
  }
  mandua::sync::AutoSync sync(
      mandua::sync::DeviceJob(root),
      [&](const mandua::sync::AutoStatus& status) {
        label.Set(status);
        if (mandua::sync::ChangedLocalFiles(status.report)) {
          screen.PostEvent(mandua::NotesChangedEvent());
        } else {
          screen.PostEvent(ftxui::Event::Custom);
        }
      },
      automatic);
  workspace.OnChange([&sync] {
    sync.Changed();
  });
  mandua::TuiHost host;
  host.status = [&label] {
    return label.Get();
  };
  host.news = [&label] {
    return label.Take();
  };
  host.sync = [&label] {
    return label.Status();
  };
  host.wake = [&screen] {
    screen.PostEvent(ftxui::Event::Custom);
  };
  host.request = [&sync, &label] {
    label.Ask();
    sync.Request();
  };
  host.copy = Copy;
  host.schedule = [&autosave](int milliseconds) {
    autosave.Start(milliseconds);
  };
  host.auto_sync = [&sync, &label](bool enabled) {
    label.SetAutomatic(enabled);
    sync.SetEnabled(enabled);
  };
  std::optional<std::filesystem::path> next;
  host.open = [&next, &screen](const std::filesystem::path& folder) {
    next = folder;
    screen.ExitLoopClosure()();
  };
  host.home = true;
  host.mouse = [&mouse](bool taken) {
    mouse.Set(taken);
  };
  {
    // Only what changes is sent, which matters far from here.
    mandua::FrameStream frames(std::cout);
    Resizes resizes;
    screen.Loop(ftxui::CatchEvent(
        mandua::MakeTui(workspace, screen.ExitLoopClosure(), host),
        [&frames, &resizes](const ftxui::Event& event) {
          // With Ctrl+L the user asks for it, as in other programs.
          const bool asked = event == ftxui::Event::CtrlL;
          if (resizes.Take() || asked) frames.Forget();
          return asked;
        }));
  }
  // The cursor that the user had chosen, and not the usual one.
  std::cout << "\x1b[0 q" << std::flush;
  workspace.OnChange({});
  mandua::KeepNotesFolder(root);
  return next;
}

// Waits until there are notes to open, asking while they are missing.
std::optional<std::filesystem::path> Find(std::filesystem::path root) {
  using mandua::Tr;
  while (mandua::IsMissing(root)) {
    mandua::Speak(mandua::LoadSettings(root).language);
    std::cout << Tr("Your notes folder is not here") << '\n'
              << mandua::TellMissing(root) << "\n\n"
              << Tr("Press Enter to look again, or type the path of another "
                    "folder:")
              << ' ' << std::flush;
    std::string typed;
    if (!std::getline(std::cin, typed)) return std::nullopt;
    if (typed.empty()) continue;
    const auto path = mandua::TypedPath(typed);
    try {
      if (!std::filesystem::exists(path)) {
        std::cout << Tr("There is no folder {0}. Create it? [y/N]",
                        mandua::ShortPath(path))
                  << ' ' << std::flush;
        std::string answer;
        std::getline(std::cin, answer);
        // Also as Spanish says it.
        if (answer.empty() ||
            std::string_view("yYsS").find(answer[0]) == std::string::npos) {
          continue;
        }
        std::filesystem::create_directories(path);
      }
      static_cast<void>(mandua::LookAtFolder(path));
      mandua::RememberNotesFolder(path);
      root = path;
    } catch (const std::exception& error) {
      std::cout << error.what() << '\n';
    }
  }
  return root;
}

}  // namespace

int main(int argc, char** argv) {
  mandua::SetPlaces(mandua::PlacesOfUser());
  if (argc > 2) {
    std::cerr << "mandua-tui [<folder>]\n";
    return 2;
  }
  if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
    std::cerr << "mandua-tui: an interactive terminal is required\n";
    return 2;
  }
  try {
    const std::filesystem::path root =
        argc == 2 ? std::filesystem::path(argv[1]) : mandua::NotesFolder();
    for (auto next = Find(root); next;) next = Run(*next);
  } catch (const std::exception& error) {
    std::cerr << "mandua-tui: " << error.what() << '\n';
    return 1;
  }
  return 0;
}
