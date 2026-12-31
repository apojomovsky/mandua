#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/screen.hpp>

#include "mandua/commands.h"

#include "bench.h"

namespace mandua::testing {
namespace {

const Event kAltM = Event::Special("\x1bm");
const Event kAltP = Event::Special("\x1bp");
const Event kMoveRight = Event::Special("\x1b[6;6~");
const Event kMoveLeft = Event::Special("\x1b[1;4D");

std::string Screen80(const Bench& bench, int rows = 24) {
  auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(80),
                                      ftxui::Dimension::Fixed(rows));
  ftxui::Render(screen, bench.tui->Render());
  return Plain(screen);
}

bool Holds(const std::string& text, const std::string& wanted) {
  return text.find(wanted) != std::string::npos;
}

}  // namespace

TEST_CASE("menus: every command is in one, and each fits in 80 by 24") {
  Bench bench("n\n");
  bench.Press(Event::F10);
  Screen80(bench);
  std::string all;
  for (int i = 0; i < 7; ++i) {
    const auto screen = Screen80(bench);
    CHECK(Holds(screen, "File  Edit  Format  View  Go  Devices  Help"));
    all += screen;
    bench.Press(Event::ArrowRight);
  }
  // After the last comes the first.
  CHECK(Holds(Screen80(bench), "New Folder"));
  for (const auto& command : mandua::kCommands) {
    const std::string title(command.ticked != nullptr ? command.ticked
                                                      : command.title);
    INFO(title);
    CHECK(Holds(all, " " + title + " ") == command.In(mandua::App::kTerminal));
  }
}

TEST_CASE("menus: keys choose, and the text keeps its selection") {
  Bench bench("one two\n");
  bench.Press(kShiftRight, 3).Press(kAltM).Press(Event::ArrowRight, 2);
  CHECK(Says(bench, "Subtitle"));
  // Bold is after four styles and a line.
  bench.Press(Event::ArrowDown, 4).Press(Event::Return);
  CHECK(bench.Saved() == "**one** two\n");
  // Upwards from the first is the last.
  bench.Press(Event::F10).Press(Event::ArrowUp).Press(Event::Return);
  CHECK(bench.quits == 1);
  // Without choosing, typing goes on, over what is selected.
  bench.Press(Event::F10).Press(Event::Escape);
  Type(bench.tui, "X");
  CHECK(bench.Saved() == "**X** two\n");
}

TEST_CASE("menus: what is on has a tick") {
  Bench bench("one\n");
  const auto view = [&] {
    bench.Press(Event::F10).Press(Event::ArrowLeft, 4);
    const auto screen = Screen80(bench);
    bench.Press(Event::Escape);
    return screen;
  };
  CHECK(Holds(view(), "✓ Live Preview"));
  CHECK(Holds(view(), "  Vim Mode"));
  CHECK(Holds(view(), "  Preview "));
  Command(bench, "Toggle Vim Mode");
  Command(bench, "Toggle Live Preview");
  bench.Press(Event::Escape, 2).Press(Event::Character('p'));
  CHECK(Holds(view(), "✓ Vim Mode"));
  CHECK(Holds(view(), "  Live Preview"));
  CHECK(Holds(view(), "✓ Preview "));
}

TEST_CASE("menus: a small window shows the part with the selection") {
  Bench bench("one\n");
  bench.Press(Event::F10);
  Screen80(bench, 12);
  CHECK_FALSE(Holds(Screen80(bench, 12), "Quit"));
  bench.Press(Event::ArrowUp);
  const auto screen = Screen80(bench, 12);
  CHECK(Holds(screen, "Quit"));
  CHECK_FALSE(Holds(screen, "New Note"));
}

TEST_CASE("menus: the mouse opens them, chooses and closes") {
  Bench bench("one\n");
  Click(bench, "menu");
  CHECK(Says(bench, "New Folder"));
  Click(bench, "View");
  CHECK(Says(bench, "Sidebar"));
  // Lines are not for clicking, and neither is the frame.
  auto line = Where(bench, "Show Diagrams");
  ++line.y;
  Click(bench, line);
  // The last one, which this screen has no room for until it is reached.
  bench.Press(Event::ArrowUp);
  Point(bench.tui, Where(bench, "Vim Mode"), Mouse::None, Mouse::Moved);
  bench.Press(Event::Return);
  Type(bench.tui, "x");
  CHECK(bench.Saved() == "ne\n");
  Click(bench, "menu");
  Click(bench, "Edit");
  Click(bench, "Undo");
  CHECK(bench.Saved() == "one\n");
  Click(bench, "menu");
  Click(bench, Pointer{58, 17});
  CHECK_FALSE(Says(bench, "New Folder"));
  // From a question, which is left without an answer.
  Write(bench, "f/a.md", "a\n");
  bench.Press(Event::Escape, 2).Press(Event::ArrowUp, 2);
  Type(bench.tui, "d");
  Click(bench, "menu");
  bench.Press(Event::Escape);
  Type(bench.tui, "y");
  CHECK(std::filesystem::exists(bench.temporary.Path() / "f/a.md"));
}

TEST_CASE("tabs move along their row, up to its ends") {
  Bench bench("n\n");
  OpenThree(bench);
  const auto order = [&] {
    std::string names;
    for (const char c : Tabs(bench)) {
      if (c == 'n' || c == 'b' || c == 'c') names += c;
    }
    return names;
  };
  REQUIRE(order() == "nbc");
  bench.Press(kMoveRight);
  CHECK(order() == "nbc");
  bench.Press(kMoveLeft);
  CHECK(order() == "ncb");
  Command(bench, "Move Tab Left");
  bench.Press(kMoveLeft);
  CHECK(order() == "cnb");
  bench.Press(kMoveRight);
  CHECK(order() == "ncb");
  // It is still the one being edited.
  Type(bench.tui, "X");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "c.md") == "Xgamma\n");
}

TEST_CASE("Alt+P goes from editing to reading and back") {
  Bench bench("some **bold** text\n");
  bench.Press(kAltP);
  CHECK(Says(bench, "p source"));
  CHECK(bench.Screen()[0] == "some bold text");
  bench.Press(kAltP);
  Type(bench.tui, "X");
  CHECK(bench.Saved() == "Xsome **bold** text\n");
}

TEST_CASE("what was trashed comes back") {
  Bench bench("n\n");
  Write(bench, "f/other.md", "o\n");
  bench.Press(Event::Escape, 2);
  Command(bench, "Restore Last Trashed");
  CHECK(Says(bench, "There is nothing to restore"));
  bench.Press(Event::ArrowUp, 2);
  Type(bench.tui, "dy");
  CHECK_FALSE(Says(bench, "other"));
  Type(bench.tui, "u");
  CHECK(Says(bench, "Restored f"));
  CHECK(Sidebar(bench) == Rows{" ▾ f", "   other", " n"});
  CHECK(Disk(bench, "f/other.md") == "o\n");
  OpenNote(bench, "other");
  Command(bench, "Move to Trash");
  Type(bench.tui, "u");
  bench.Press(Event::Return);
  Type(bench.tui, "X");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "f/other.md") == "Xo\n");
}

}  // namespace mandua::testing
