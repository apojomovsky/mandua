#pragma once

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/screen/screen.hpp>

#include "mandua/commands.h"
#include "mandua/pane_layout.h"
#include "mandua/places.h"
#include "mandua/settings.h"

#include "terminal/colours.h"
#include "terminal/tui.h"
#include "test_directory.h"

/** @brief What the tests of the terminal app share. */
namespace mandua::testing {

using ftxui::Event;
using ftxui::Mouse;

inline void Type(const ftxui::Component& tui, const std::string& text) {
  // As a terminal does, a letter at a time and not a byte.
  for (std::size_t at = 0; at < text.size();) {
    std::size_t end = at + 1;
    while (end < text.size() && (text[end] & 0xC0) == 0x80) ++end;
    tui->OnEvent(Event::Character(text.substr(at, end - at)));
    at = end;
  }
}

// Changes the setting of Vim modes, the second of the settings.
inline void ToggleVim(const ftxui::Component& tui) {
  Type(tui, ",");
  tui->OnEvent(Event::ArrowDown);
  tui->OnEvent(Event::Return);
  tui->OnEvent(Event::Escape);
}

// What is on the screen without colours, which would split words.
inline std::string Plain(const ftxui::Screen& screen) {
  std::string text;
  for (int y = 0; y < screen.dimy(); ++y) {
    for (int x = 0; x < screen.dimx(); ++x) {
      text += screen.PixelAt(x, y).character;
    }
    text += '\n';
  }
  return text;
}

inline std::string Draw(const ftxui::Component& tui) {
  auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(100),
                                      ftxui::Dimension::Fixed(20));
  ftxui::Render(screen, tui->Render());
  return Plain(screen);
}

inline std::string Bytes(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input),
          std::istreambuf_iterator<char>()};
}

inline const Event kShiftRight = Event::Special("\x1b[1;2C");
inline const Event kShiftEnd = Event::Special("\x1b[1;2F");
inline const Event kShiftDown = Event::Special("\x1b[1;2B");
inline const Event kCtrlHome = Event::Special("\x1b[1;5H");
inline const Event kCtrlEnd = Event::Special("\x1b[1;5F");

// One note open for editing on a small screen.
struct Bench {
  explicit Bench(const std::string& body, const std::string& settings = "") {
    std::filesystem::create_directories(temporary.Path() / ".mandua");
    std::ofstream(temporary.Path() / ".mandua" / "settings") << settings;
    std::ofstream(temporary.Path() / "n.md", std::ios::binary) << body;
    host.copy = [this](const std::string& text) {
      copied = text;
    };
    host.schedule = [this](int milliseconds) {
      scheduled = milliseconds;
    };
    Restart();
    tui->OnEvent(Event::Return);
    Screen();
  }

  // Closes the app and opens it again on the same notes.
  void Restart() {
    tui.reset();
    workspace.emplace(temporary.Path());
    tui = mandua::MakeTui(
        *workspace,
        [this] {
          ++quits;
        },
        host);
    Screen();
  }

  ftxui::Screen Frame() const {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(60),
                                        ftxui::Dimension::Fixed(20));
    ftxui::Render(screen, tui->Render());
    return screen;
  }

  // The rows of the note, without styles or trailing blanks.
  std::vector<std::string> Screen() const {
    const auto screen = Frame();
    std::vector<std::string> rows;
    for (int y = 5; y < 15; ++y) {
      std::string row;
      for (int x = 32; x < 59; ++x) {
        const auto& glyph = screen.PixelAt(x, y).character;
        row += glyph.empty() ? " " : glyph;
      }
      row.erase(row.find_last_not_of(' ') + 1);
      rows.push_back(row);
    }
    return rows;
  }

  std::string Saved() {
    tui->OnEvent(Event::CtrlS);
    return Bytes(temporary.Path() / "n.md");
  }

  Bench& Press(const Event& event, int times = 1) {
    for (int i = 0; i < times; ++i) tui->OnEvent(event);
    return *this;
  }

  void Paste(const std::string& text) {
    tui->OnEvent(Event::Special("\x1b[200~"));
    for (const char c : text) {
      tui->OnEvent(c == '\n' ? Event::Return : Event::Character(c));
    }
    tui->OnEvent(Event::Special("\x1b[201~"));
  }

  TemporaryDirectory temporary;
  mandua::TuiHost host;
  std::optional<mandua::Workspace> workspace;
  std::string copied;
  int scheduled = 0;
  int quits = 0;
  ftxui::Component tui;
};

struct Pointer {
  int x = 0;
  int y = 0;
};

inline void Point(const ftxui::Component& tui, Pointer at, Mouse::Button button,
                  Mouse::Motion motion, bool control = false) {
  Mouse mouse;
  mouse.button = button;
  mouse.motion = motion;
  mouse.control = control;
  mouse.x = at.x;
  mouse.y = at.y;
  tui->OnEvent(Event::Mouse("", mouse));
}

// Finds a text on the screen of a bench.
inline Pointer Where(const Bench& bench, const std::string& wanted) {
  const auto screen = bench.Frame();
  for (int y = 0; y < screen.dimy(); ++y) {
    for (int x = 0; x < screen.dimx(); ++x) {
      std::string row;
      for (int i = x; i < screen.dimx() && row.size() < wanted.size(); ++i) {
        row += screen.PixelAt(i, y).character;
      }
      if (row == wanted) return {x, y};
    }
  }
  FAIL("Not on the screen: " << wanted);
  return {};
}

inline void Click(Bench& bench, Pointer at, bool control = false) {
  Point(bench.tui, at, Mouse::Left, Mouse::Pressed, control);
  bench.Frame();
  Point(bench.tui, at, Mouse::Left, Mouse::Released, control);
  bench.Frame();
}

inline void Click(Bench& bench, const std::string& wanted,
                  bool control = false) {
  Click(bench, Where(bench, wanted), control);
}

inline void DragTo(Bench& bench, Pointer from, Pointer to) {
  Point(bench.tui, from, Mouse::Left, Mouse::Pressed);
  bench.Frame();
  Point(bench.tui, to, Mouse::Left, Mouse::Moved);
  bench.Frame();
  Point(bench.tui, to, Mouse::Left, Mouse::Released);
  bench.Frame();
}

inline void Write(Bench& bench, const std::string& name,
                  const std::string& body) {
  const auto path = bench.temporary.Path() / name;
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << body;
  bench.tui->OnEvent(mandua::NotesChangedEvent());
  bench.Frame();
}

inline std::string Disk(const Bench& bench, const std::string& name = "n.md") {
  return Bytes(bench.temporary.Path() / name);
}

// The rows of the sidebar, without trailing blanks.
inline std::vector<std::string> Sidebar(const Bench& bench) {
  const auto screen = bench.Frame();
  std::vector<std::string> rows;
  for (int y = 5; y < 16; ++y) {
    std::string row;
    for (int x = 1; x < 31; ++x) row += screen.PixelAt(x, y).character;
    row.erase(row.find_last_not_of(' ') + 1);
    if (!row.empty()) rows.push_back(row);
  }
  return rows;
}

using Rows = std::vector<std::string>;

// Replaces the name being asked for, and accepts it.
inline void Name(Bench& bench, const std::string& name) {
  bench.Press(Event::Backspace, 60);
  Type(bench.tui, name);
  bench.Press(Event::Return);
}

inline bool Says(const Bench& bench, const std::string& text) {
  return Plain(bench.Frame()).find(text) != std::string::npos;
}

// Runs a command by its whole name.
inline void Command(Bench& bench, const std::string& title) {
  bench.Press(Event::CtrlP);
  Type(bench.tui, ">" + title);
  bench.Press(Event::Return);
}

inline const Event kNextTab = Event::Special("\x1b[6;5~");
inline const Event kPreviousTab = Event::Special("\x1b[5;5~");
inline const Event kBack = Event::Special("\x1b[1;3D");
inline const Event kForward = Event::Special("\x1b[1;3C");

// The names on the row of tabs.
inline std::string Tabs(const Bench& bench) {
  const auto screen = bench.Frame();
  std::string row;
  for (int x = 32; x < 59; ++x) row += screen.PixelAt(x, 3).character;
  row.erase(row.find_last_not_of(' ') + 1);
  return row;
}

inline Pointer OnTabs(const Bench& bench, const std::string& glyph) {
  const auto screen = bench.Frame();
  for (int x = 32; x < 59; ++x) {
    if (screen.PixelAt(x, 3).character == glyph) return {x, 3};
  }
  FAIL("Not on the tabs: " << glyph);
  return {};
}

inline void OpenNote(Bench& bench, const std::string& name) {
  bench.Press(Event::CtrlP);
  Type(bench.tui, name);
  bench.Press(Event::Return);
}

inline const Event kSplit = Event::Special("\x1c");
inline const Event kPreviousPane = Event::Special("\x1b[17;2~");
inline const Event kSidePreview = Event::Special("\x1bv");

inline mandua::PaneLayout Leaf(const std::vector<std::string>& notes,
                               const std::string& shown) {
  mandua::PaneLayout leaf;
  leaf.notes = notes;
  leaf.shown = shown;
  return leaf;
}

inline mandua::PaneLayout Columns(mandua::PaneLayout left,
                                  mandua::PaneLayout right) {
  mandua::PaneLayout layout;
  layout.kind = mandua::PaneLayout::Kind::kColumns;
  layout.parts = {std::move(left), std::move(right)};
  return layout;
}

// What quitting stores, by starting again.
inline mandua::Session Restarted(Bench& bench) {
  bench.tui.reset();
  bench.tui = mandua::MakeTui(*bench.workspace, [] {});
  bench.Frame();
  return mandua::LoadSession(bench.temporary.Path());
}

// Row 5 of a bench with three notes "n", "b" and "c", all open.
inline void OpenThree(Bench& bench) {
  Write(bench, "b.md", "beta\n");
  Write(bench, "c.md", "gamma\n");
  OpenNote(bench, "b");
  OpenNote(bench, "c");
}

// Leaves the editor for the formatted view.
inline void Read(Bench& bench) {
  bench.Press(Event::Escape, 2).Press(Event::Character('p'));
}

inline std::string Joined(const std::vector<std::string>& rows) {
  std::string all;
  for (const auto& row : rows) all += row + "\n";
  return all;
}

}  // namespace mandua::testing
