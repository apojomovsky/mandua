#include <termios.h>
#include <unistd.h>

#include <exception>
#include <iostream>

#include <ftxui/component/screen_interactive.hpp>

#include "tui/tui.h"

namespace {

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
    screen.Loop(mandua::MakeTui(workspace, screen.ExitLoopClosure()));
  } catch (const std::exception& error) {
    std::cerr << "mandua-tui: " << error.what() << '\n';
    return 1;
  }
  return 0;
}
