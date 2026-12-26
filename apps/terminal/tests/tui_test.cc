#include "terminal/tui.h"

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
#include "test_directory.h"

using ftxui::Event;

namespace {

void Type(const ftxui::Component& tui, const std::string& text) {
  for (const char c : text) tui->OnEvent(Event::Character(c));
}

// Changes the first of the settings.
void ToggleVim(const ftxui::Component& tui) {
  Type(tui, ",");
  tui->OnEvent(Event::Return);
  tui->OnEvent(Event::Escape);
}

// What is on the screen without colours, which would split words.
std::string Plain(const ftxui::Screen& screen) {
  std::string text;
  for (int y = 0; y < screen.dimy(); ++y) {
    for (int x = 0; x < screen.dimx(); ++x) {
      text += screen.PixelAt(x, y).character;
    }
    text += '\n';
  }
  return text;
}

std::string Draw(const ftxui::Component& tui) {
  auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(100),
                                      ftxui::Dimension::Fixed(20));
  ftxui::Render(screen, tui->Render());
  return Plain(screen);
}

std::string Bytes(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input),
          std::istreambuf_iterator<char>()};
}

}  // namespace

TEST_CASE("a note can be created, edited, searched and trashed by keyboard") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  int quits = 0;
  auto tui = mandua::MakeTui(workspace, [&] {
    ++quits;
  });

  Type(tui, "nwork/Ideas");
  tui->OnEvent(Event::Return);
  Type(tui, "hello");
  tui->OnEvent(Event::CtrlS);
  REQUIRE(workspace.Read("work/Ideas") == "# Ideas\n\nhello");
  tui->OnEvent(Event::Escape);
  tui->OnEvent(Event::Escape);
  REQUIRE(Draw(tui).find("▾ work") != std::string::npos);

  Type(tui, "/zzz");
  REQUIRE(Draw(tui).find("No matching notes") != std::string::npos);
  tui->OnEvent(Event::Escape);

  Type(tui, "dx");
  REQUIRE(workspace.Read("work/Ideas").has_value());
  Type(tui, "dy");
  REQUIRE_FALSE(workspace.Read("work/Ideas").has_value());
  Type(tui, "q");
  REQUIRE(quits == 1);
}

TEST_CASE(
    "the terminal app tells what arrived and which note has two versions") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  mandua::sync::SyncMessage message;
  auto tui = mandua::MakeTui(workspace, [] {}, {.news = [&] {
                               return std::exchange(message, {});
                             }});
  const auto shows = [&](const char* text) {
    return Draw(tui).find(text) != std::string::npos;
  };
  message.text = "Received Groceries";
  tui->OnEvent(ftxui::Event::Custom);
  CHECK(shows("Received Groceries"));
  tui->OnEvent(ftxui::Event::ArrowDown);
  CHECK_FALSE(shows("Received Groceries"));

  message.notice = "Your version is in b-conflict";
  message.text = "Received Groceries";
  tui->OnEvent(mandua::NotesChangedEvent());
  CHECK(shows("b-conflict"));
  tui->OnEvent(ftxui::Event::Escape);
  CHECK_FALSE(shows("b-conflict"));

  message.notice = "Your version is in a-conflict";
  tui->OnEvent(mandua::NotesChangedEvent());
  tui->OnEvent(ftxui::Event::ArrowDown);
  CHECK(shows("a-conflict"));
  // While typing, Esc keeps its meaning.
  tui->OnEvent(ftxui::Event::Return);
  Type(tui, "i");
  CHECK(shows("a-conflict"));
  tui->OnEvent(ftxui::Event::Escape);
  CHECK(shows("a-conflict"));
  tui->OnEvent(ftxui::Event::Escape);
  CHECK_FALSE(shows("a-conflict"));
}

TEST_CASE("changes arriving from elsewhere are shown without losing edits") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  int requested = 0;
  auto tui = mandua::MakeTui(workspace, [] {},
                             {.status =
                                  [] {
                                    return std::string("Synced");
                                  },
                              .request =
                                  [&] {
                                    ++requested;
                                  }});
  REQUIRE(Draw(tui).find("Synced") != std::string::npos);
  Type(tui, "s");
  REQUIRE(requested == 1);

  std::ofstream(temporary.Path() / "a.md") << "from elsewhere";
  std::ofstream(temporary.Path() / "new.md") << "another";
  tui->OnEvent(mandua::NotesChangedEvent());
  REQUIRE(Draw(tui).find("from elsewhere") != std::string::npos);
  REQUIRE(Draw(tui).find("new") != std::string::npos);

  tui->OnEvent(Event::Return);
  std::ofstream(temporary.Path() / "a.md") << "changed again";
  tui->OnEvent(mandua::NotesChangedEvent());
  REQUIRE(Draw(tui).find("changed again") != std::string::npos);

  Type(tui, "mine ");
  std::ofstream(temporary.Path() / "a.md") << "theirs";
  tui->OnEvent(mandua::NotesChangedEvent());
  REQUIRE(Draw(tui).find("mine ") != std::string::npos);
  tui->OnEvent(Event::CtrlS);
  REQUIRE(workspace.Read("a") == "theirs");
  REQUIRE(workspace.Read("a-conflict") == "mine changed again");
}

TEST_CASE("quitting saves, and unmodified notes are left untouched") {
  TemporaryDirectory temporary;
  const std::string original = "# T\r\n\r\n\tindented\r\n";
  std::ofstream(temporary.Path() / "t.md", std::ios::binary) << original;
  mandua::Workspace workspace(temporary.Path());
  int quits = 0;
  auto tui = mandua::MakeTui(workspace, [&] {
    ++quits;
  });
  REQUIRE(Draw(tui).find('\t') == std::string::npos);
  tui->OnEvent(Event::Return);
  tui->OnEvent(Event::CtrlS);
  REQUIRE(Bytes(temporary.Path() / "t.md") == original);
  Type(tui, "x");
  tui->OnEvent(Event::CtrlQ);
  REQUIRE(quits == 1);
  REQUIRE(Bytes(temporary.Path() / "t.md") == "x" + original);
}

TEST_CASE("escape sequences in notes are never drawn, and are kept") {
  TemporaryDirectory temporary;
  const std::string original = "a\x1b]0;owned\x07";
  std::ofstream(temporary.Path() / "e.md", std::ios::binary) << original;
  mandua::Workspace workspace(temporary.Path());
  auto tui = mandua::MakeTui(workspace, [] {});
  tui->OnEvent(Event::Return);
  Type(tui, "x");
  tui->OnEvent(Event::CtrlS);
  REQUIRE(Draw(tui).find("\x1b]0") == std::string::npos);
  REQUIRE(Bytes(temporary.Path() / "e.md") == "x" + original);
}

TEST_CASE("the selected note stays visible in a long list") {
  TemporaryDirectory temporary;
  std::filesystem::create_directory(temporary.Path() / "f");
  for (int i = 100; i < 300; ++i) {
    std::ofstream(temporary.Path() / "f" / (std::to_string(i) + ".md")) << "x";
  }
  mandua::Workspace workspace(temporary.Path());
  auto tui = mandua::MakeTui(workspace, [] {});
  for (int i = 0; i < 150; ++i) tui->OnEvent(Event::ArrowDown);
  REQUIRE(Draw(tui).find("250") != std::string::npos);
}

TEST_CASE("Vim mode is toggled from the list, kept, and edits the file") {
  TemporaryDirectory temporary;
  std::ofstream(temporary.Path() / "v.md", std::ios::binary)
      << "ñandú uno\r\ndos\r\n";
  mandua::Workspace workspace(temporary.Path());
  auto tui = mandua::MakeTui(workspace, [] {});
  ToggleVim(tui);
  tui->OnEvent(Event::Return);
  REQUIRE(Draw(tui).find("NORMAL") != std::string::npos);

  Type(tui, "ciwche");
  tui->OnEvent(Event::Escape);
  Type(tui, "jdd");
  tui->OnEvent(Event::CtrlS);
  REQUIRE(Bytes(temporary.Path() / "v.md") == "che uno\r\n");

  Type(tui, "u");
  Type(tui, "u");
  tui->OnEvent(Event::CtrlS);
  REQUIRE(Bytes(temporary.Path() / "v.md") == "ñandú uno\r\ndos\r\n");
  tui->OnEvent(Event::CtrlR);
  tui->OnEvent(Event::CtrlS);
  REQUIRE(Bytes(temporary.Path() / "v.md") == "che uno\r\ndos\r\n");

  Type(tui, "ggVy");
  REQUIRE(Draw(tui).find("NORMAL") != std::string::npos);
  Type(tui, "v");
  REQUIRE(Draw(tui).find("VISUAL") != std::string::npos);
  tui->OnEvent(Event::Escape);
  // Esc in Normal mode saves and returns to the list.
  tui->OnEvent(Event::Escape);
  Type(tui, "q");

  auto reopened = mandua::MakeTui(workspace, [] {});
  reopened->OnEvent(Event::Return);
  REQUIRE(Draw(reopened).find("NORMAL") != std::string::npos);
}

TEST_CASE("a note can be read formatted and scrolled") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  std::string body = "## Plan\n\nsome **bold** words\n\n- [x] done\n\n";
  for (int i = 0; i < 30; ++i) body += "paragraph\n\n";
  body += "the \x1b]0;evil\x07 end\n";
  std::ofstream(temporary.Path() / "a.md", std::ios::binary) << body;
  auto tui = mandua::MakeTui(workspace, [] {});

  Type(tui, "p");
  auto screen = Draw(tui);
  REQUIRE(screen.find("Plan") != std::string::npos);
  REQUIRE(screen.find("## Plan") == std::string::npos);
  REQUIRE(screen.find("**") == std::string::npos);
  REQUIRE(screen.find("☑") != std::string::npos);
  REQUIRE(screen.find("end") == std::string::npos);

  for (int i = 0; i < 20; ++i) {
    tui->OnEvent(Event::PageDown);
    screen = Draw(tui);
  }
  REQUIRE(screen.find("end") != std::string::npos);
  REQUIRE(screen.find("\x1b]0;") == std::string::npos);
  // Scrolling stops at the end, so one step back moves at once.
  tui->OnEvent(Event::PageUp);
  REQUIRE(Draw(tui).find("end") == std::string::npos);

  Type(tui, "p");
  // Beside the list the note looks formatted too.
  screen = Draw(tui);
  REQUIRE(screen.find("Plan") != std::string::npos);
  REQUIRE(screen.find("## Plan") == std::string::npos);
  tui->OnEvent(Event::Return);
  REQUIRE(Draw(tui).find("## ") != std::string::npos);
  REQUIRE(Bytes(temporary.Path() / "a.md") == body);
}

TEST_CASE("a failed save keeps the buffer until quit is repeated") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  int quits = 0;
  auto tui = mandua::MakeTui(workspace, [&] {
    ++quits;
  });
  tui->OnEvent(Event::Return);
  Type(tui, "x");
  std::filesystem::remove(temporary.Path() / "a.md");
  std::filesystem::create_directory(temporary.Path() / "a.md");
  tui->OnEvent(Event::CtrlQ);
  REQUIRE(quits == 0);
  REQUIRE(Draw(tui).find("Save failed") != std::string::npos);
  tui->OnEvent(Event::CtrlQ);
  REQUIRE(quits == 1);
}

TEST_CASE("wiki links are followed and listed") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  std::ofstream(temporary.Path() / "a.md") << "[[b]]\n";
  auto tui = mandua::MakeTui(workspace, [] {});

  tui->OnEvent(Event::Return);
  tui->OnEvent(Event::Special("\x1d"));
  REQUIRE(workspace.Read("b") == "# b\n\n");

  tui->OnEvent(Event::Escape);
  tui->OnEvent(Event::Escape);
  Type(tui, "l");
  REQUIRE(Draw(tui).find("a: [[b]]") != std::string::npos);
  tui->OnEvent(Event::Return);
  Type(tui, "seen ");
  tui->OnEvent(Event::CtrlS);
  REQUIRE(workspace.Read("a") == "seen [[b]]\n");
}

TEST_CASE("the cursor is always visible while text is edited") {
  using Shape = ftxui::Screen::Cursor::Shape;
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  std::string body =
      "alpha\n\nbe\xc3\xb1"
      "a\n";
  for (int i = 0; i < 40; ++i) body += "line\n";
  workspace.Create("a");
  workspace.Save("a", "# a\n\n", body + "last");
  auto tui = mandua::MakeTui(workspace, [] {});
  const auto cursor = [&] {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(100),
                                        ftxui::Dimension::Fixed(20));
    ftxui::Render(screen, tui->Render());
    return screen.cursor();
  };
  REQUIRE(cursor().shape == Shape::Hidden);

  // Plain editing: a bar that follows the arrows.
  tui->OnEvent(Event::Return);
  const auto home = cursor();
  REQUIRE(home.shape == Shape::BarBlinking);
  tui->OnEvent(Event::ArrowRight);
  REQUIRE(cursor().x == home.x + 1);
  REQUIRE(cursor().y == home.y);
  tui->OnEvent(Event::Escape);
  tui->OnEvent(Event::Escape);

  // The search and the name of a new note have one too.
  Type(tui, "/");
  REQUIRE(cursor().shape == Shape::BarBlinking);
  REQUIRE(cursor().x < 10);
  tui->OnEvent(Event::Escape);
  Type(tui, "nab");
  REQUIRE(cursor().shape == Shape::BarBlinking);
  tui->OnEvent(Event::Escape);
  REQUIRE(cursor().shape == Shape::Hidden);

  // Vim: a block, or a bar while inserting.
  ToggleVim(tui);
  tui->OnEvent(Event::Return);
  REQUIRE(cursor().shape == Shape::BlockBlinking);
  // The place in the note is kept.
  REQUIRE(cursor().x == home.x + 1);
  Type(tui, "0");
  Type(tui, "i");
  REQUIRE(cursor().shape == Shape::BarBlinking);
  tui->OnEvent(Event::Escape);
  // Selecting: on the moving end, past a character of two bytes.
  Type(tui, "jjve");
  REQUIRE(cursor().shape == Shape::BlockBlinking);
  REQUIRE(cursor().x == home.x + 3);
  REQUIRE(cursor().y == home.y + 2);
  Type(tui, "o");
  REQUIRE(cursor().x == home.x);
  Type(tui, "k");
  REQUIRE(cursor().y == home.y + 1);
  REQUIRE(cursor().x == home.x);
  tui->OnEvent(Event::Escape);
  // The view follows it.
  REQUIRE(Draw(tui).find("last") == std::string::npos);
  Type(tui, "G");
  REQUIRE(Draw(tui).find("last") != std::string::npos);
  REQUIRE(cursor().shape == Shape::BlockBlinking);
  Type(tui, "vk");
  // The selection ends after the first letter.
  REQUIRE(Draw(tui).find("ast") != std::string::npos);
  REQUIRE(cursor().shape == Shape::BlockBlinking);
  tui->OnEvent(Event::Escape);
  // An empty note has a place to type as well.
  Type(tui, "ggVGd");
  REQUIRE(cursor().shape == Shape::BlockBlinking);
  REQUIRE(cursor().x == home.x);
  REQUIRE(cursor().y == home.y);
}

TEST_CASE("Vim searches, commands and the clipboard work in the terminal") {
  TemporaryDirectory temporary;
  std::ofstream(temporary.Path() / "v.md") << "one\n\ttwo\none\n";
  mandua::Workspace workspace(temporary.Path());
  std::string copied;
  mandua::TuiHost host;
  host.copy = [&](const std::string& text) {
    copied = text;
  };
  auto tui = mandua::MakeTui(workspace, [] {}, host);
  ToggleVim(tui);
  tui->OnEvent(Event::Return);
  Type(tui, "/tw");
  REQUIRE(Draw(tui).find("/tw") != std::string::npos);
  tui->OnEvent(Event::Return);
  Type(tui, "\"+yy");
  REQUIRE(copied == "\ttwo\n");
  Type(tui, "\"+p:%s/one/uno/");
  tui->OnEvent(Event::Return);
  REQUIRE(Draw(tui).find("2 replacements") != std::string::npos);
  Type(tui, ":w");
  tui->OnEvent(Event::Return);
  REQUIRE(Bytes(temporary.Path() / "v.md") == "uno\n\ttwo\n\ttwo\nuno\n");
  // Esc leaves the prompt first, and the note only after that.
  Type(tui, "/x");
  tui->OnEvent(Event::Escape);
  REQUIRE(Draw(tui).find("NORMAL") != std::string::npos);
  Type(tui, "x.:q");
  tui->OnEvent(Event::Return);
  REQUIRE(Draw(tui).find("NORMAL") == std::string::npos);
  REQUIRE(Bytes(temporary.Path() / "v.md") == "uno\n\ttwo\n\ttwo\no\n");
}

namespace {

const Event kShiftRight = Event::Special("\x1b[1;2C");
const Event kShiftEnd = Event::Special("\x1b[1;2F");
const Event kShiftDown = Event::Special("\x1b[1;2B");
const Event kCtrlHome = Event::Special("\x1b[1;5H");
const Event kCtrlEnd = Event::Special("\x1b[1;5F");

// One note open for editing on a small screen.
struct Bench {
  explicit Bench(const std::string& body, const std::string& settings = "") {
    std::filesystem::create_directories(temporary.Path() / ".mandua");
    std::ofstream(temporary.Path() / ".mandua" / "settings") << settings;
    std::ofstream(temporary.Path() / "n.md", std::ios::binary) << body;
    mandua::TuiHost host;
    host.copy = [this](const std::string& text) {
      copied = text;
    };
    host.schedule = [this](int milliseconds) {
      scheduled = milliseconds;
    };
    workspace.emplace(temporary.Path());
    tui = mandua::MakeTui(
        *workspace,
        [this] {
          ++quits;
        },
        host);
    tui->OnEvent(Event::Return);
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
  std::optional<mandua::Workspace> workspace;
  std::string copied;
  int scheduled = 0;
  int quits = 0;
  ftxui::Component tui;
};

}  // namespace

TEST_CASE("terminal: long lines wrap between words and under their list item") {
  Bench bench(
      "\none two three four five six seven\n"
      "- one two three four five six seven\n"
      "abcdefghijklmnopqrstuvwxyz0123456789\n");
  auto rows = bench.Screen();
  CHECK(rows[1] == "one two three four five");
  CHECK(rows[2] == "six seven");
  CHECK(rows[3] == "• one two three four five");
  CHECK(rows[4] == "  six seven");
  CHECK(rows[5] == "abcdefghijklmnopqrstuvwxyz");
  CHECK(rows[6] == "0123456789");
  // Moving down goes by rows, and typing lands where the cursor shows.
  bench.Press(Event::ArrowDown, 2);
  CHECK(bench.Frame().cursor().y == 7);
  Type(bench.tui, "X");
  CHECK(bench.Saved().find("five Xsix") != std::string::npos);

  Bench wide("one two three four five six seven\n", "wrap=off\n");
  CHECK(wide.Screen()[1].empty());
  wide.Press(Event::End);
  CHECK(wide.Screen()[0].ends_with("six seven"));
}

TEST_CASE("terminal: symbols show only on the line being edited") {
  Bench bench(
      "\n# Big\nsome **bold** and [text](http://x.y)\n- [x] done\n- [ ] open\n"
      "> said\n---\n");
  auto rows = bench.Screen();
  CHECK(rows[1] == "Big");
  CHECK(rows[2] == "some bold and text");
  CHECK(rows[3] == "☑ done");
  CHECK(rows[4] == "☐ open");
  CHECK(rows[5] == "▎ said");
  CHECK(rows[6].starts_with("─────"));
  const auto screen = bench.Frame();
  CHECK(screen.PixelAt(32, 6).bold);
  CHECK(screen.PixelAt(37, 7).bold);
  CHECK_FALSE(screen.PixelAt(32, 7).bold);
  CHECK(screen.PixelAt(34, 8).strikethrough);
  CHECK_FALSE(screen.PixelAt(32, 8).strikethrough);
  CHECK_FALSE(screen.PixelAt(34, 9).strikethrough);
  bench.Press(Event::ArrowDown);
  CHECK(bench.Screen()[1] == "# Big");
  bench.Press(Event::ArrowDown);
  CHECK(bench.Screen()[1] == "Big");
  CHECK(bench.Screen()[2].starts_with("some **bold**"));
  // Leaving the note formats every line.
  bench.Press(Event::Escape, 2);
  CHECK(bench.Screen()[2] == "some bold and text");

  Bench plain("\n# Big\n", "live_preview=off\n");
  CHECK(plain.Screen()[1] == "# Big");
}

TEST_CASE("terminal: finished tasks are struck through, also when reading") {
  Bench bench("- [x] done **now**\n  - [ ] inside\n- [ ] open\n\nend\n");
  const auto struck = [&] {
    std::string text;
    const auto screen = bench.Frame();
    for (int y = 0; y < screen.dimy(); ++y) {
      for (int x = 0; x < screen.dimx(); ++x) {
        const auto& pixel = screen.PixelAt(x, y);
        if (pixel.strikethrough) text += pixel.character;
      }
    }
    return text;
  };
  bench.Press(Event::Escape, 2);
  CHECK(struck() == "done now");
  Type(bench.tui, "p");
  CHECK(struck() == "done now");
}

TEST_CASE("terminal: tabs and control characters are shown safely and kept") {
  Bench bench("\ta\x07z\r\nñ漢b\r\n", "line_numbers=on\n");
  CHECK(bench.Screen()[0] == "1     a·z");
  bench.Press(Event::ArrowDown).Press(Event::End);
  const auto before = bench.Frame().cursor();
  CHECK(before.x == 32 + 2 + 4);
  bench.Press(Event::Return);
  Type(bench.tui, "c");
  CHECK(bench.Saved() == "\ta\x07z\r\nñ漢b\r\nc\r\n");
}

TEST_CASE("terminal: typing undoes by word and other edits at once") {
  Bench bench("");
  Type(bench.tui, "one two");
  bench.Press(Event::CtrlZ);
  CHECK(bench.Saved() == "one ");
  bench.Press(Event::CtrlZ);
  CHECK(bench.Saved().empty());
  bench.Press(Event::CtrlY, 2);
  CHECK(bench.Saved() == "one two");
  bench.Press(Event::Backspace, 3);
  bench.Press(Event::CtrlZ);
  CHECK(bench.Saved() == "one two");
  bench.Paste("\n- a\n- b\n");
  CHECK(bench.Saved() == "one two\n- a\n- b\n");
  bench.Press(Event::CtrlZ);
  CHECK(bench.Saved() == "one two");
  // A new edit forgets what was undone.
  Type(bench.tui, "!");
  bench.Press(Event::CtrlY);
  CHECK(bench.Saved() == "one two!");
}

TEST_CASE("terminal: text is selected, replaced, copied and moved") {
  Bench bench("one two\nthree\n");
  bench.Press(Event::ArrowRightCtrl).Press(kShiftEnd);
  CHECK(bench.Frame().PixelAt(36, 5).inverted);
  bench.Press(Event::CtrlC);
  CHECK(bench.copied == "two");
  CHECK(bench.quits == 0);
  Type(bench.tui, "2");
  CHECK(bench.Saved() == "one 2\nthree\n");
  bench.Press(Event::Home).Press(kShiftRight, 3).Press(Event::CtrlX);
  bench.Press(kCtrlEnd).Press(Event::CtrlV);
  CHECK(bench.Saved() == " 2\nthree\none");
  bench.Press(Event::CtrlA).Press(Event::Delete);
  CHECK(bench.Saved().empty());
  bench.Press(Event::CtrlC);
  CHECK(bench.quits == 0);
  bench.Press(Event::Escape, 2).Press(Event::CtrlC);
  CHECK(bench.quits == 1);
}

TEST_CASE("terminal: every code for Home and End is understood") {
  Bench bench("abc\n");
  for (const auto* end : {"\x1b[4~", "\x1b[8~", "\x1bOF"}) {
    bench.Press(Event::Special(end));
    CHECK(bench.Frame().cursor().x == 35);
    bench.Press(Event::Special("\x1b[1~"));
    CHECK(bench.Frame().cursor().x == 32);
  }
}

TEST_CASE("terminal: lists continue, and tab indents") {
  Bench bench("- [x] one\n");
  bench.Press(Event::End).Press(Event::Return);
  Type(bench.tui, "two");
  CHECK(bench.Saved() == "- [x] one\n- [ ] two\n");
  bench.Press(Event::Return).Press(Event::Return);
  CHECK(bench.Saved() == "- [x] one\n- [ ] two\n\n");
  bench.Press(kCtrlHome).Press(kShiftDown, 2).Press(Event::Tab);
  CHECK(bench.Saved() == "    - [x] one\n    - [ ] two\n\n");
  bench.Press(Event::TabReverse);
  CHECK(bench.Saved() == "- [x] one\n- [ ] two\n\n");
  bench.Press(kCtrlEnd);
  Type(bench.tui, "a");
  bench.Press(Event::Tab);
  CHECK(bench.Saved() == "- [x] one\n- [ ] two\n\na   ");
}

TEST_CASE("terminal: formats are applied and tasks ticked") {
  Bench bench("one two\n- [ ] task\n");
  bench.Press(Event::CtrlT);
  CHECK(Draw(bench.tui).find("title") != std::string::npos);
  Type(bench.tui, "b");
  CHECK(bench.Saved() == "**one** two\n- [ ] task\n");
  bench.Press(Event::CtrlZ);
  bench.Press(Event::CtrlT);
  Type(bench.tui, "1");
  CHECK(bench.Saved() == "# one two\n- [ ] task\n");
  bench.Press(Event::ArrowDown).Press(Event::CtrlT);
  Type(bench.tui, "x");
  CHECK(bench.Saved() == "# one two\n- [x] task\n");
  // Another key leaves the note alone.
  bench.Press(Event::CtrlT);
  Type(bench.tui, "z");
  CHECK(bench.Saved() == "# one two\n- [x] task\n");
}

TEST_CASE("terminal: note names are offered after two brackets") {
  Bench bench("");
  bench.workspace->Create("work/Road map");
  bench.workspace->Create("Groceries");
  Type(bench.tui, "[[");
  CHECK(Draw(bench.tui).find("Groceries") != std::string::npos);
  Type(bench.tui, "roa");
  bench.Press(Event::Return);
  CHECK(bench.Saved() == "[[Road map]]");
  Type(bench.tui, " [[");
  bench.Press(Event::Escape);
  Type(bench.tui, "x");
  bench.Press(Event::Return);
  CHECK(bench.Saved() == "[[Road map]] [[x\n");
}

TEST_CASE("terminal: text is found within the note") {
  Bench bench("Alpha\nbeta alpha\n");
  bench.Press(Event::CtrlF);
  Type(bench.tui, "alp");
  CHECK(bench.Frame().PixelAt(32, 5).inverted);
  bench.Press(Event::Return);
  CHECK(bench.Frame().PixelAt(37, 6).inverted);
  bench.Press(Event::ArrowUp);
  CHECK(bench.Frame().PixelAt(32, 5).inverted);
  Type(bench.tui, "zz");
  CHECK(Draw(bench.tui).find("Not found") != std::string::npos);
  bench.Press(Event::Backspace, 2).Press(Event::Escape);
  Type(bench.tui, "X");
  CHECK(bench.Saved() == "Xha\nbeta alpha\n");
}

TEST_CASE("terminal: notes save themselves after a pause") {
  Bench bench("a", "autosave_ms=500\n");
  CHECK(bench.scheduled == 0);
  Type(bench.tui, "b");
  CHECK(bench.scheduled == 500);
  CHECK(Draw(bench.tui).find("Unsaved") != std::string::npos);
  bench.Press(mandua::AutosaveEvent());
  CHECK(Bytes(bench.temporary.Path() / "n.md") == "ba");
  CHECK(Draw(bench.tui).find("Saved") != std::string::npos);
  CHECK(Draw(bench.tui).find("1 word ") != std::string::npos);
  // Typing goes on as the same step.
  Type(bench.tui, "c");
  bench.Press(Event::CtrlZ);
  CHECK(bench.Saved() == "a");
}

TEST_CASE("terminal: pasting is never taken for commands") {
  Bench bench("a\n", "vim=on\n");
  bench.Paste("dd\n- x\n- y");
  CHECK(bench.Saved() == "dd\n- x\n- ya\n");
  Type(bench.tui, "u");
  CHECK(bench.Saved() == "a\n");
  bench.Press(Event::Escape);
  bench.Paste("dy");
  CHECK(bench.workspace->Read("n") == "a\n");
  Type(bench.tui, "/");
  bench.Paste("n");
  CHECK(bench.Frame().PixelAt(4, 3).character == "n");
}

TEST_CASE("terminal: long notes scroll with the cursor and beside the list") {
  std::string body;
  for (int i = 1; i <= 100; ++i) body += "l" + std::to_string(i) + "\n";
  Bench bench(body);
  bench.Press(Event::PageDown);
  CHECK(bench.Screen()[0] != "l1");
  bench.Press(kCtrlEnd);
  Type(bench.tui, "end");
  auto rows = bench.Screen();
  CHECK(std::find(rows.begin(), rows.end(), "end") != rows.end());
  bench.Press(kCtrlHome);
  CHECK(bench.Screen()[0] == "l1");
  bench.Press(Event::Escape, 2).Press(Event::PageDown);
  CHECK(bench.Screen()[0] != "l1");
  bench.Press(Event::PageUp);
  CHECK(bench.Screen()[0] == "l1");
}

TEST_CASE("terminal: any keys keep the note whole, and all of it undoes") {
  const Event keys[] = {Event::ArrowUp,
                        Event::ArrowDown,
                        Event::ArrowLeft,
                        Event::ArrowRight,
                        Event::ArrowLeftCtrl,
                        Event::ArrowRightCtrl,
                        Event::Home,
                        Event::End,
                        Event::PageUp,
                        Event::PageDown,
                        kShiftRight,
                        kShiftDown,
                        kShiftEnd,
                        kCtrlEnd,
                        kCtrlHome,
                        Event::Return,
                        Event::Backspace,
                        Event::Delete,
                        Event::Tab,
                        Event::TabReverse,
                        Event::CtrlX,
                        Event::CtrlV,
                        Event::CtrlZ,
                        Event::CtrlY,
                        Event::Character("a"),
                        Event::Character(" "),
                        Event::Character("ñ"),
                        Event::Character("漢"),
                        Event::Character("["),
                        Event::Character("*"),
                        Event::Character("-"),
                        Event::Character("#")};
  const std::string body =
      "# T\r\n\r\n- [x] a **b** [[c]]\r\n\t- ñandú\r\n> q\r\n---\r\n"
      "a long paragraph that wraps around the edge\r\n| a | b |\r\n";
  std::mt19937 random(11);
  for (int round = 0; round < 24; ++round) {
    const std::string settings = std::string(round % 2 ? "vim=on\n" : "") +
                                 (round % 3 ? "" : "wrap=off\n") +
                                 (round % 5 ? "" : "line_numbers=on\n");
    Bench bench(body, settings);
    if (round % 2) Type(bench.tui, "i");
    for (int i = 0; i < 80; ++i) {
      const auto& key = keys[random() % std::size(keys)];
      bench.Press(key);
      const auto cursor = bench.Frame().cursor();
      REQUIRE(cursor.shape != ftxui::Screen::Cursor::Shape::Hidden);
      REQUIRE(cursor.x >= 32);
      REQUIRE(cursor.y >= 5);
    }
    bench.Press(Event::CtrlY, 200);
    const auto last = bench.Saved();
    bench.Press(Event::CtrlZ, 200);
    CHECK(bench.Saved() == body);
    bench.Press(Event::CtrlY, 200);
    CHECK(bench.Saved() == last);
  }
}

namespace {

using ftxui::Mouse;

struct Pointer {
  int x = 0;
  int y = 0;
};

void Point(const ftxui::Component& tui, Pointer at, Mouse::Button button,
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
Pointer Where(const Bench& bench, const std::string& wanted) {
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

void Click(Bench& bench, Pointer at, bool control = false) {
  Point(bench.tui, at, Mouse::Left, Mouse::Pressed, control);
  bench.Frame();
  Point(bench.tui, at, Mouse::Left, Mouse::Released, control);
  bench.Frame();
}

void Click(Bench& bench, const std::string& wanted, bool control = false) {
  Click(bench, Where(bench, wanted), control);
}

void DragTo(Bench& bench, Pointer from, Pointer to) {
  Point(bench.tui, from, Mouse::Left, Mouse::Pressed);
  bench.Frame();
  Point(bench.tui, to, Mouse::Left, Mouse::Moved);
  bench.Frame();
  Point(bench.tui, to, Mouse::Left, Mouse::Released);
  bench.Frame();
}

void Write(Bench& bench, const std::string& name, const std::string& body) {
  const auto path = bench.temporary.Path() / name;
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << body;
  bench.tui->OnEvent(mandua::NotesChangedEvent());
  bench.Frame();
}

std::string Disk(const Bench& bench, const std::string& name = "n.md") {
  return Bytes(bench.temporary.Path() / name);
}

}  // namespace

TEST_CASE("mouse: checkboxes are ticked without moving the cursor") {
  Bench bench("first\n- [ ] one\n- [x] two\n");
  Click(bench, "☐");
  CHECK(bench.Saved() == "first\n- [x] one\n- [x] two\n");
  Type(bench.tui, "A");
  CHECK(bench.Saved() == "Afirst\n- [x] one\n- [x] two\n");
  Click(bench, Where(bench, "☑"));
  Click(bench, "☑");
  CHECK(bench.Saved() == "Afirst\n- [ ] one\n- [ ] two\n");
  bench.Press(Event::CtrlZ);
  CHECK(bench.Saved() == "Afirst\n- [ ] one\n- [x] two\n");

  // Beside the list, and in the formatted view, a tick is saved at once.
  bench.Press(Event::Escape, 2);
  Click(bench, "☐");
  CHECK(Disk(bench) == "Afirst\n- [x] one\n- [x] two\n");
  CHECK(bench.Frame().ToString().find("⏎ edit") != std::string::npos);
  Type(bench.tui, "p");
  auto second = Where(bench, "☑");
  ++second.y;
  Click(bench, second);
  CHECK(Disk(bench) == "Afirst\n- [x] one\n- [ ] two\n");
}

TEST_CASE("mouse: a tick keeps a Vim selection and read-only notes") {
  Bench vim("- [ ] one\nword\n", "vim=on\n");
  Type(vim.tui, "jvl");
  Click(vim, "☐");
  Type(vim.tui, "d");
  CHECK(vim.Saved() == "- [x] one\nrd\n");

  const std::string binary = "- [ ] a\xff\n";
  Bench locked("\n" + binary);
  Click(locked, "☐");
  CHECK(Disk(locked) == "\n" + binary);
}

TEST_CASE("mouse: notes are opened from the list") {
  Bench bench("body of n\n");
  Write(bench, "f/other.md", "body of other\n");
  Type(bench.tui, "x");
  // Editing goes on in the other note, and the first is saved.
  Click(bench, "other");
  CHECK(Disk(bench) == "xbody of n\n");
  Type(bench.tui, "y");
  bench.Press(Event::Escape, 2);
  CHECK(Disk(bench, "f/other.md") == "ybody of other\n");

  // From the list a click only shows the note, and a second one edits it.
  Click(bench, Pointer{3, 7});
  CHECK(bench.Screen()[0] == "xbody of n");
  Type(bench.tui, "p");
  Type(bench.tui, "p");
  CHECK(Disk(bench) == "xbody of n\n");
  // Not its tab, which has the same name.
  const Pointer row{5, 6};
  Click(bench, row);
  Click(bench, row);
  Type(bench.tui, "z");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "f/other.md") == "yzbody of other\n");
}

TEST_CASE("mouse: a click in the note edits there") {
  Bench bench("one **two** three\nshort\n\nlast\n");
  bench.Press(Event::Escape, 2);
  Click(bench, "three");
  Type(bench.tui, "X");
  auto past = Where(bench, "short");
  past.x += 15;
  Click(bench, past);
  Type(bench.tui, "Y");
  Click(bench, Pointer{40, 13});
  Type(bench.tui, "Z");
  CHECK(bench.Saved() == "one **two** Xthree\nshortY\n\nlast\nZ");
}

TEST_CASE("mouse: dragging and double clicks select") {
  // The symbols of the first line do not appear while the button is down.
  Bench bench("start\n**one** two three\nnext line\n");
  auto from = Where(bench, "one");
  auto to = Where(bench, "two");
  to.x += 2;
  DragTo(bench, from, to);
  bench.Press(Event::CtrlC);
  CHECK(bench.copied == "one** two");
  bench.Press(Event::ArrowDown, 2);
  DragTo(bench, Where(bench, "next"), Where(bench, "two"));
  bench.Press(Event::CtrlC);
  CHECK(bench.copied == "two three\nn");
  const auto word = Where(bench, "line");
  Click(bench, Pointer{word.x + 1, word.y});
  Click(bench, Pointer{word.x + 1, word.y});
  Type(bench.tui, "row");
  CHECK(bench.Saved() == "start\n**one** two three\nnext row\n");

  Bench vim("one two three\n", "vim=on\n");
  from = Where(vim, "two");
  DragTo(vim, from, {from.x + 2, from.y});
  CHECK(vim.Frame().ToString().find("VISUAL") != std::string::npos);
  Type(vim.tui, "d");
  CHECK(vim.Saved() == "one  three\n");
  Type(vim.tui, "i");
  Click(vim, "three");
  Type(vim.tui, "X");
  CHECK(vim.Saved() == "one  Xthree\n");
  vim.Press(Event::Escape);
  from = Where(vim, "Xthree");
  DragTo(vim, {from.x + 5, from.y}, from);
  Type(vim.tui, "x");
  CHECK(vim.Saved() == "one  \n");
}

TEST_CASE("mouse: links are followed") {
  Bench bench("see [[other]] now\n");
  Write(bench, "other.md", "- [[n]] back\n");
  // A plain click places the cursor.
  Click(bench, "other]]");
  CHECK(bench.Screen()[0] == "see [[other]] now");
  Click(bench, "other]]", true);
  CHECK(bench.Screen()[0].ends_with("[[n]] back"));
  bench.Press(Event::Escape, 2);
  // Reading goes on in the formatted view.
  Type(bench.tui, "p");
  const auto bullet = Where(bench, "• ");
  Click(bench, Pointer{bullet.x + 2, bullet.y});
  CHECK(bench.Frame().ToString().find("p source") != std::string::npos);
  CHECK(bench.Screen()[0] == "see other now");
  Type(bench.tui, "l");
  Click(bench, "other: ");
  CHECK(bench.Screen()[0].ends_with("[[n]] back"));
}

TEST_CASE("mouse: formats and offered names are picked") {
  Bench bench("word\n");
  Write(bench, "other.md", "x");
  bench.Press(Event::CtrlT);
  Click(bench, "checklist");
  CHECK(bench.Saved() == "- [ ] word\n");
  bench.Press(Event::CtrlT);
  Click(bench, "numbers");
  CHECK(bench.Saved() == "1. word\n");
  bench.Press(Event::End);
  Type(bench.tui, " [[");
  const auto cursor = bench.Frame().cursor();
  Click(bench, Pointer{cursor.x + 1, cursor.y + 1});
  CHECK(bench.Saved() == "1. word [[other]]\n");
}

TEST_CASE("mouse: the wheel scrolls without moving the cursor") {
  std::string body;
  for (int i = 0; i < 60; ++i) body += "l" + std::to_string(i) + "\n";
  Bench bench(body);
  for (int i = 0; i < 80; ++i) {
    Write(bench, "z" + std::to_string(100 + i) + ".md", "note\n");
  }
  Point(bench.tui, {40, 8}, Mouse::WheelDown, Mouse::Pressed);
  CHECK(bench.Screen()[0] == "l3");
  CHECK(bench.Frame().cursor().shape == ftxui::Screen::Cursor::Shape::Hidden);
  Type(bench.tui, "X");
  CHECK(bench.Screen()[0] == "Xl0");
  Point(bench.tui, {40, 8}, Mouse::WheelUp, Mouse::Pressed);
  CHECK(bench.Screen()[0] == "Xl0");

  for (int i = 0; i < 100; ++i) {
    Point(bench.tui, {5, 8}, Mouse::WheelDown, Mouse::Pressed);
  }
  Click(bench, "z179");
  CHECK(bench.Screen()[0] == "note");
  CHECK(Disk(bench).starts_with("Xl0"));
  bench.Press(Event::Escape, 2);
  for (int i = 0; i < 100; ++i) {
    Point(bench.tui, {5, 8}, Mouse::WheelUp, Mouse::Pressed);
  }
  Where(bench, "z100");
  bench.Press(Event::ArrowUp);
  Where(bench, "z178");
}

TEST_CASE("mouse: it can be given back to the terminal") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  std::vector<bool> taken;
  mandua::TuiHost host;
  host.mouse = [&](bool on) {
    taken.push_back(on);
  };
  auto tui = mandua::MakeTui(workspace, [] {}, host);
  Type(tui, "m");
  CHECK(taken == std::vector<bool>{true, false});
  CHECK_FALSE(mandua::LoadSettings(temporary.Path()).mouse);
}

TEST_CASE("mouse: any clicks and keys keep the note whole, and undo") {
  const std::string body =
      "# T\r\n\r\n- [x] a **b** c\r\n\t- ñandú\r\n> q\r\n---\r\n"
      "a long paragraph that wraps around the edge 漢字\r\n- [ ] d\r\n";
  const Mouse::Button buttons[] = {Mouse::Left, Mouse::Left, Mouse::Left,
                                   Mouse::WheelUp, Mouse::WheelDown};
  const Event keys[] = {Event::Character("a"), Event::Character("ñ"),
                        Event::Backspace,      Event::Return,
                        Event::CtrlV,          Event::CtrlX,
                        Event::CtrlZ,          Event::ArrowDown};
  std::mt19937 random(5);
  for (int round = 0; round < 24; ++round) {
    const std::string settings = std::string(round % 2 ? "vim=on\n" : "") +
                                 (round % 3 ? "" : "wrap=off\n") +
                                 (round % 5 ? "" : "line_numbers=on\n");
    Bench bench(body, settings);
    if (round % 2) Type(bench.tui, "i");
    for (int i = 0; i < 120; ++i) {
      if (random() % 4 == 0) {
        bench.Press(keys[random() % std::size(keys)]);
      } else {
        const Pointer at{32 + static_cast<int>(random() % 27),
                         5 + static_cast<int>(random() % 10)};
        // Dragging also leaves the note.
        const Pointer to{static_cast<int>(random() % 60),
                         static_cast<int>(random() % 20)};
        Point(bench.tui, at, buttons[random() % std::size(buttons)],
              Mouse::Pressed);
        if (random() % 2) Point(bench.tui, to, Mouse::Left, Mouse::Moved);
        if (random() % 8) Point(bench.tui, to, Mouse::Left, Mouse::Released);
      }
      bench.Frame();
    }
    bench.Press(Event::CtrlY, 200);
    const auto last = bench.Saved();
    bench.Press(Event::CtrlZ, 400);
    CHECK(bench.Saved() == body);
    bench.Press(Event::CtrlY, 400);
    CHECK(bench.Saved() == last);
  }
}

namespace {

// The rows of the sidebar, without trailing blanks.
std::vector<std::string> Sidebar(const Bench& bench) {
  const auto screen = bench.Frame();
  std::vector<std::string> rows;
  for (int y = 5; y < 15; ++y) {
    std::string row;
    for (int x = 1; x < 31; ++x) row += screen.PixelAt(x, y).character;
    row.erase(row.find_last_not_of(' ') + 1);
    if (!row.empty()) rows.push_back(row);
  }
  return rows;
}

using Rows = std::vector<std::string>;

// Replaces the name being asked for, and accepts it.
void Name(Bench& bench, const std::string& name) {
  bench.Press(Event::Backspace, 60);
  Type(bench.tui, name);
  bench.Press(Event::Return);
}

bool Says(const Bench& bench, const std::string& text) {
  return Plain(bench.Frame()).find(text) != std::string::npos;
}

}  // namespace

TEST_CASE("folders: they fold by key and by click") {
  Bench bench("n\n");
  Write(bench, "a/b/deep.md", "deep\n");
  Write(bench, "a/top.md", "top\n");
  bench.Press(Event::Escape, 2);
  const Rows open{" ▾ a", "   ▾ b", "     deep", "   top", " n"};
  CHECK(Sidebar(bench) == open);
  bench.Press(Event::ArrowUp, 2);
  CHECK(bench.Screen()[0] == "deep");
  // Out to the folder, fold it, and on to the one around.
  bench.Press(Event::ArrowLeft, 2);
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   ▸ b", "   top", " n"});
  bench.Press(Event::ArrowLeft, 2);
  CHECK(Sidebar(bench) == Rows{" ▸ a", " n"});
  // The note stays on the right.
  CHECK(bench.Screen()[0] == "deep");
  bench.Press(Event::ArrowRight);
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   ▸ b", "   top", " n"});
  bench.Press(Event::ArrowRight).Press(Event::Return);
  CHECK(Sidebar(bench) == open);
  Click(bench, "▾ a");
  CHECK(Sidebar(bench) == Rows{" ▸ a", " n"});
  // Search looks inside, and nothing folds there.
  Type(bench.tui, "/deep");
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   ▾ b", "     deep"});
  bench.Press(Event::Return);
  Click(bench, "▾ b");
  bench.Press(Event::ArrowLeft);
  CHECK(Sidebar(bench).size() == 3);
  bench.Press(Event::Escape);
  CHECK(Sidebar(bench) == Rows{" ▸ a", " n"});
  // Editing the note shown unfolds what hides it, and goes on after a click.
  Click(bench, Pointer{32, 5});
  CHECK(Sidebar(bench) == open);
  Click(bench, "▾ a");
  Type(bench.tui, "X");
  CHECK(bench.Screen()[0] == "Xdeep");
}

TEST_CASE("folders: they are created, filled and removed") {
  Bench bench("n\n");
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "f");
  Name(bench, "work/plans");
  CHECK(Sidebar(bench) == Rows{" ▾ work", "   ▾ plans", " n"});
  // A new note starts in the selected folder.
  Type(bench.tui, "n");
  Type(bench.tui, "first");
  bench.Press(Event::Return).Press(Event::Escape, 2);
  CHECK(Disk(bench, "work/plans/first.md") == "# first\n\n");
  Type(bench.tui, "f");
  Name(bench, "work/plans");
  CHECK(Says(bench, "New folder:"));
  CHECK(Says(bench, "already"));
  Name(bench, "empty");
  CHECK(Says(bench, "Created folder empty"));
  Type(bench.tui, "d");
  CHECK(Says(bench, "Removed folder empty"));
  CHECK_FALSE(std::filesystem::exists(bench.temporary.Path() / "empty"));
}

TEST_CASE("folders: notes and folders are renamed and links follow") {
  Bench bench("see [[other]]\n");
  Write(bench, "f/other.md", "back to [[n]]\n");
  // While editing, the text not yet saved comes along.
  Type(bench.tui, "X");
  bench.Press(Event::F2);
  Name(bench, "f/other");
  CHECK(Says(bench, "already"));
  Name(bench, "g/main");
  CHECK(Disk(bench, "g/main.md") == "Xsee [[other]]\n");
  CHECK(Disk(bench, "f/other.md") == "back to [[main]]\n");
  Type(bench.tui, "Y");
  bench.Press(Event::Escape, 2);
  CHECK(Disk(bench, "g/main.md") == "XYsee [[other]]\n");
  CHECK(Sidebar(bench) == Rows{" ▾ f", "   other", " ▾ g", "   main"});

  bench.Press(Event::ArrowLeft);
  Type(bench.tui, "r");
  Name(bench, "f/inside");
  CHECK(Sidebar(bench) == Rows{" ▾ f", "   ▾ inside", "     main", "   other"});
  CHECK(bench.Screen()[0] == "XYsee other");
  Type(bench.tui, "r");
  Name(bench, "f/inside/itself");
  CHECK(Says(bench, "New name:"));
  bench.Press(Event::Escape);
  // The open note is still the same file.
  bench.Press(Event::ArrowRight).Press(Event::Return);
  Type(bench.tui, "Z");
  bench.Press(Event::Escape);
  CHECK(Disk(bench, "f/inside/main.md").starts_with("XYZ"));
}

TEST_CASE("folders: trash asks, and tells what a folder holds") {
  Bench bench("n\n");
  Write(bench, "f/a.md", "a\n");
  Write(bench, "f/b.md", "b\n");
  bench.Press(Event::Escape, 2).Press(Event::ArrowUp);
  Type(bench.tui, "c");
  CHECK(Disk(bench, "f/b copy.md") == "b\n");
  CHECK(Says(bench, "Created f/b copy"));
  Type(bench.tui, "dy");
  CHECK_FALSE(std::filesystem::exists(bench.temporary.Path() / "f/b copy.md"));
  CHECK(bench.Screen()[0] == "n");
  bench.Press(Event::ArrowUp).Press(Event::ArrowLeft);
  Type(bench.tui, "c");
  CHECK(Says(bench, "Only notes"));
  bench.Press(Event::Delete);
  CHECK(Says(bench, "Move f with 2 notes"));
  Type(bench.tui, "x");
  CHECK(Disk(bench, "f/a.md") == "a\n");
  Type(bench.tui, "dy");
  CHECK(Sidebar(bench) == Rows{" n"});
  CHECK(Disk(bench, ".trash/f-2/a.md") == "a\n");
  // Nothing is left to show.
  Type(bench.tui, "dy");
  CHECK(Says(bench, "No notes yet"));
  Type(bench.tui, "dcrp");
  bench.Press(Event::Return).Press(Event::ArrowLeft).Press(Event::ArrowDown);
}

TEST_CASE("folders: notes and folders are moved by dragging") {
  Bench bench("n\n");
  Write(bench, "a/x.md", "x\n");
  Write(bench, "b/y.md", "y\n");
  bench.Press(Event::Escape, 2);
  // Rows: a, x, b, y, n.
  const auto at = [](int row) {
    return Pointer{4, 5 + row};
  };
  DragTo(bench, at(4), at(0));
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   n", "   x", " ▾ b", "   y"});
  CHECK(Says(bench, "Moved to a/n"));
  // Onto a note, the folder of that note; folders do not fold when dragged.
  DragTo(bench, at(3), at(1));
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   ▾ b", "     y", "   n", "   x"});
  // Neither into itself nor where it already is, nor outside the list.
  DragTo(bench, at(0), at(2));
  DragTo(bench, at(4), at(0));
  DragTo(bench, at(4), {40, 8});
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   ▾ b", "     y", "   n", "   x"});
  // Below everything means no folder, and a key cancels.
  Point(bench.tui, at(2), Mouse::Left, Mouse::Pressed);
  Point(bench.tui, at(8), Mouse::Left, Mouse::Moved);
  CHECK(Says(bench, "Move a/b/y to the top"));
  bench.Press(Event::Escape);
  Point(bench.tui, at(8), Mouse::Left, Mouse::Released);
  CHECK(Sidebar(bench).size() == 5);
  DragTo(bench, at(2), at(8));
  CHECK(Sidebar(bench) == Rows{" ▾ a", "   ▾ b", "   n", "   x", " y"});
  CHECK(Disk(bench, "y.md") == "y\n");
}

TEST_CASE("folders: any keys and clicks in the list keep every note") {
  const Event keys[] = {Event::ArrowUp,
                        Event::ArrowDown,
                        Event::ArrowLeft,
                        Event::ArrowRight,
                        Event::Return,
                        Event::Escape,
                        Event::Escape,
                        Event::Escape,
                        Event::Character("r"),
                        Event::Character("f"),
                        Event::Character("n"),
                        Event::Character("d"),
                        Event::Character("y"),
                        Event::Character("/"),
                        Event::Character("a"),
                        Event::Character("c"),
                        Event::Character("p"),
                        Event::Backspace,
                        Event::F2,
                        Event::CtrlN};
  // Long enough that the keys that edit cannot wear a note away.
  const auto body = [](const std::string& line) {
    std::string text;
    for (int i = 0; i < 40; ++i) text += line + "\n";
    return text;
  };
  std::mt19937 random(7);
  for (int round = 0; round < 12; ++round) {
    Bench bench(body("unique-n"));
    Write(bench, "a/x.md", body("unique-x"));
    Write(bench, "a/b/y.md", body("unique-y"));
    Write(bench, "c/z.md", body("unique-z"));
    bench.Press(Event::Escape, 2);
    for (int i = 0; i < 150; ++i) {
      if (random() % 3) {
        bench.Press(keys[random() % std::size(keys)]);
      } else {
        const Pointer at{4, 5 + static_cast<int>(random() % 8)};
        const Pointer to{4, 5 + static_cast<int>(random() % 8)};
        DragTo(bench, at, random() % 2 ? at : to);
      }
      bench.Frame();
    }
    bench.Press(Event::CtrlQ);
    CHECK(bench.quits == 1);
    // Trashed ones count too.
    std::string all;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(
             bench.temporary.Path())) {
      if (entry.path().extension() == ".md") all += Bytes(entry.path());
    }
    for (const std::string line : {"-n", "-x", "-y", "-z"}) {
      int found = 0;
      for (auto at = all.find(line); at != std::string::npos;
           at = all.find(line, at + 1)) {
        ++found;
      }
      CHECK(found >= 20);
    }
  }
}

namespace {

// Runs a command by its whole name.
void Command(Bench& bench, const std::string& title) {
  bench.Press(Event::CtrlP);
  Type(bench.tui, ">" + title);
  bench.Press(Event::Return);
}

}  // namespace

TEST_CASE("palette: notes are found, opened and created") {
  Bench bench("n\n");
  Write(bench, "work/Road map.md", "map\n");
  Type(bench.tui, "X");
  bench.Press(Event::CtrlP);
  CHECK(Disk(bench) == "Xn\n");
  CHECK(bench.Frame().cursor().shape != ftxui::Screen::Cursor::Shape::Hidden);
  Type(bench.tui, "rmap");
  CHECK(bench.Frame().cursor().shape != ftxui::Screen::Cursor::Shape::Hidden);
  CHECK(Says(bench, "Road map"));
  bench.Press(Event::Return);
  Type(bench.tui, "Y");
  bench.Press(Event::CtrlP).Press(Event::CtrlP);
  Type(bench.tui, "Z");
  CHECK(bench.Saved() == "Xn\n");
  CHECK(Disk(bench, "work/Road map.md") == "YZmap\n");
  // The last row creates what no note is called.
  bench.Press(Event::CtrlP);
  Type(bench.tui, "new/idea");
  CHECK(Says(bench, "Create \"new/idea\""));
  bench.Press(Event::ArrowDown, 9).Press(Event::Return);
  CHECK(Disk(bench, "new/idea.md") == "# idea\n\n");
  // Existing names are not offered again.
  bench.Press(Event::CtrlP);
  Type(bench.tui, "new/idea");
  CHECK_FALSE(Says(bench, "Create"));
  bench.Press(Event::Escape);
  Type(bench.tui, "still typing");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "new/idea.md") == "# idea\n\nstill typing");
}

TEST_CASE("palette: every command of the terminal app is listed") {
  Bench bench("n\n");
  bench.Press(Event::Escape, 2);
  for (const auto& command : mandua::kCommands) {
    if (command.id == mandua::CommandId::kPalette) continue;
    const std::string title(command.title);
    Type(bench.tui, ">" + title);
    const auto screen = bench.Frame().ToString();
    const bool listed = screen.find(" " + title + " ") != std::string::npos;
    INFO(title);
    // The query itself has no blank before it.
    CHECK(listed == command.In(mandua::App::kTerminal));
    bench.Press(Event::Escape);
  }
}

TEST_CASE("palette: commands work on the text and keep what is selected") {
  Bench bench("one two\n");
  bench.Press(kShiftRight, 3);
  Command(bench, "Bold");
  CHECK(bench.Saved() == "**one** two\n");
  Command(bench, "Undo");
  CHECK(bench.Saved() == "one two\n");
  Command(bench, "Redo");
  Command(bench, "Select All");
  Command(bench, "Cut");
  CHECK(bench.copied == "**one** two\n");
  CHECK(bench.Saved().empty());
  Command(bench, "Paste");
  bench.Press(kCtrlHome);
  Command(bench, "Checklist");
  Command(bench, "Tick or Untick");
  CHECK(bench.Saved() == "- [x] **one** two\n");
  // From the list too, where editing starts.
  bench.Press(Event::Escape, 2);
  Command(bench, "Untick");
  CHECK(bench.Saved() == "- [ ] **one** two\n");

  Bench vim("one\ntwo\n", "vim=on\n");
  Command(vim, "Select All");
  Type(vim.tui, "d");
  CHECK(vim.Saved().empty());
}

TEST_CASE("palette: commands manage notes and settings") {
  Bench bench("n [[other]]\n");
  Write(bench, "f/other.md", "o\n");
  Command(bench, "Duplicate Note");
  Type(bench.tui, "X");
  CHECK(bench.Saved() == "n [[other]]\n");
  CHECK(Disk(bench, "n copy.md") == "Xn [[other]]\n");
  // Asked while editing, a no goes back to the text.
  Command(bench, "Move to Trash");
  Type(bench.tui, "nY");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "n copy.md") == "XYn [[other]]\n");
  Command(bench, "Move to Trash");
  Type(bench.tui, "y");
  CHECK_FALSE(std::filesystem::exists(bench.temporary.Path() / "n copy.md"));
  CHECK(bench.Screen()[0] == "n other");
  Command(bench, "Toggle Live Preview");
  CHECK(bench.Screen()[0] == "n [[other]]");
  Command(bench, "Toggle Live Preview");
  Command(bench, "Copy Note Path");
  CHECK(bench.copied ==
        std::filesystem::absolute(bench.temporary.Path() / "n.md").string());
  Command(bench, "Follow Link");
  bench.Press(Event::Return);
  CHECK(bench.Screen()[0] == "o");
  Type(bench.tui, "Z");
  Command(bench, "Toggle Preview");
  CHECK(Disk(bench, "f/other.md") == "Zo\n");
  CHECK(Says(bench, "p source"));
  Click(bench, "▾ f");
  Command(bench, "Reveal Note");
  CHECK(Sidebar(bench) == Rows{" ▾ f", "   other", " n"});
  Command(bench, "About");
  CHECK(Says(bench, "Compiler"));
  bench.Press(Event::Escape);
  CHECK_FALSE(Says(bench, "Compiler"));
  Command(bench, "Quit");
  CHECK(bench.quits == 1);
}

TEST_CASE("palette: text is found, shown and opened where it is") {
  Bench bench("n\n");
  Write(bench, "work/Road map.md", "# Road map\n");
  Write(bench, "Trip.md", "# Trip\n\none\ntwo\nthree\nfour\nthe map, a road\n");
  bench.Press(Event::CtrlP);
  Type(bench.tui, "road map");
  CHECK(Says(bench, "In the text"));
  // The first is chosen, and the heading cannot be.
  const auto wide = [&] {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(120),
                                        ftxui::Dimension::Fixed(20));
    ftxui::Render(screen, bench.tui->Render());
    return Plain(screen);
  };
  CHECK(wide().find("four") == std::string::npos);
  bench.Press(Event::ArrowDown);
  CHECK(wide().find("four") != std::string::npos);
  Click(bench, "In the text");
  CHECK(Says(bench, "In the text"));
  bench.Press(Event::Return);
  Type(bench.tui, "X");
  CHECK(bench.Press(Event::CtrlS).Saved() == "n\n");
  CHECK(Disk(bench, "Trip.md") ==
        "# Trip\n\none\ntwo\nthree\nfour\nthe Xmap, a road\n");
  // Up from the first goes to the last.
  bench.Press(Event::CtrlP);
  Type(bench.tui, "road map");
  bench.Press(Event::ArrowUp).Press(Event::Return);
  CHECK(Disk(bench, "road map.md") == "# road map\n\n");
}

TEST_CASE("palette: going back to the previous note takes two keys") {
  Bench bench("n\n");
  Write(bench, "a.md", "a\n");
  Write(bench, "b.md", "b\n");
  for (const char* name : {"a", "b"}) {
    bench.Press(Event::CtrlP);
    Type(bench.tui, name);
    bench.Press(Event::Return);
  }
  for (const char* expected : {"a", "b", "a"}) {
    bench.Press(Event::CtrlP).Press(Event::Return);
    CHECK(bench.Screen()[0] == expected);
  }
}

TEST_CASE("palette: the mouse picks, scrolls and closes it") {
  Bench bench("n\n");
  Write(bench, "other.md", "o\n");
  bench.Press(Event::CtrlP);
  Click(bench, " other  ");
  CHECK(bench.Screen()[0] == "o");
  bench.Press(Event::CtrlP);
  Click(bench, Pointer{58, 18});
  Type(bench.tui, "X");
  CHECK(bench.Screen()[0] == "Xo");
  // Without notes, commands say so instead of failing.
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "dydy");
  for (const auto& command : mandua::kCommands) {
    if (!command.In(mandua::App::kTerminal)) continue;
    Command(bench, std::string(command.title));
    bench.Frame();
    bench.Press(Event::Escape, 2);
  }
  CHECK(Says(bench, "No notes yet"));
}

namespace {

const Event kNextTab = Event::Special("\x1b[6;5~");
const Event kAltLeft = Event::Special("\x1b[1;3D");

// The names on the row of tabs.
std::string Tabs(const Bench& bench) {
  const auto screen = bench.Frame();
  std::string row;
  for (int x = 32; x < 59; ++x) row += screen.PixelAt(x, 3).character;
  row.erase(row.find_last_not_of(' ') + 1);
  return row;
}

Pointer OnTabs(const Bench& bench, const std::string& glyph) {
  const auto screen = bench.Frame();
  for (int x = 32; x < 59; ++x) {
    if (screen.PixelAt(x, 3).character == glyph) return {x, 3};
  }
  FAIL("Not on the tabs: " << glyph);
  return {};
}

void OpenNote(Bench& bench, const std::string& name) {
  bench.Press(Event::CtrlP);
  Type(bench.tui, name);
  bench.Press(Event::Return);
}

}  // namespace

TEST_CASE("tabs: browsing reuses one tab, and working on notes keeps them") {
  Bench bench("n\n");
  Write(bench, "b.md", "b\n");
  Write(bench, "c.md", "c\n");
  CHECK(Tabs(bench) == "  n ×");
  bench.Press(Event::Escape, 2).Press(Event::ArrowUp);
  CHECK(Tabs(bench) == "  n  c ×");
  CHECK(bench.Frame().PixelAt(OnTabs(bench, "c").x, 3).italic);
  bench.Press(Event::ArrowUp);
  CHECK(Tabs(bench) == "  n  b ×");
  // One click and typing keeps it too.
  Click(bench, Pointer{40, 5});
  CHECK(bench.Frame().PixelAt(OnTabs(bench, "b").x, 3).italic);
  Type(bench.tui, "X");
  CHECK_FALSE(bench.Frame().PixelAt(OnTabs(bench, "b").x, 3).italic);
  OpenNote(bench, "c");
  CHECK(Tabs(bench) == "  n  b  c ×");
  CHECK(Disk(bench, "b.md").find('X') != std::string::npos);
  // Showing one again adds nothing, and undo is still there.
  bench.Press(Event::Escape, 2).Press(Event::ArrowUp);
  CHECK(Tabs(bench) == "  n  b ×  c");
  bench.Press(Event::Return).Press(Event::CtrlZ);
  CHECK(bench.Screen()[0] == "b");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "b.md") == "b\n");
}

TEST_CASE("tabs: keys and clicks switch, close and reopen them") {
  Bench bench("n\n");
  Write(bench, "f/b.md", "b\n");
  Write(bench, "c.md", "c\n");
  OpenNote(bench, "f/b");
  OpenNote(bench, "c");
  bench.Press(kNextTab);
  CHECK(bench.Screen()[0] == "n");
  Type(bench.tui, "X");
  bench.Press(kAltLeft);
  CHECK(Disk(bench) == "Xn\n");
  CHECK(bench.Screen()[0] == "c");
  bench.Press(
      Event::Special("\x1b"
                     "2"));
  CHECK(bench.Screen()[0] == "b");
  bench.Press(
      Event::Special("\x1b"
                     "9"));
  Type(bench.tui, "Y");
  bench.Press(Event::Escape, 2).Press(Event::Tab);
  CHECK(bench.Screen()[0] == "c");
  bench.Press(Event::TabReverse);
  CHECK(bench.Screen()[0] == "Yb");
  // Folding hides the note of a tab, which can still be shown.
  Click(bench, "▾ f");
  Click(bench, OnTabs(bench, "c"));
  Click(bench, OnTabs(bench, "b"));
  CHECK(bench.Screen()[0] == "Yb");
  CHECK(Sidebar(bench)[0] == " ▸ f");

  Click(bench, OnTabs(bench, "×"));
  CHECK(Tabs(bench) == "  n  c ×");
  Point(bench.tui, OnTabs(bench, "n"), Mouse::Middle, Mouse::Pressed);
  CHECK(Tabs(bench) == "  c ×");
  Type(bench.tui, "t");
  CHECK(Tabs(bench) == "  c  n ×");
  Type(bench.tui, "tt");
  CHECK(Tabs(bench) == "  c  n  b ×");
  CHECK(Says(bench, "No closed tab"));
  Command(bench, "Close Other Tabs");
  CHECK(Tabs(bench) == "  b ×");
  bench.Press(Event::CtrlW);
  CHECK(Tabs(bench).empty());
  CHECK(Says(bench, "Select a note"));
  bench.Press(Event::CtrlW);
  // A change from elsewhere does not open anything, but Enter does.
  bench.tui->OnEvent(mandua::NotesChangedEvent());
  CHECK(Tabs(bench).empty());
  bench.Press(Event::ArrowDown).Press(Event::Return);
  Type(bench.tui, "Z");
  CHECK_FALSE(Tabs(bench).empty());
}

TEST_CASE("tabs: Vim closes them, and what it copied goes along") {
  Bench bench("one\n", "vim=on\n");
  Write(bench, "b.md", "b\n");
  Type(bench.tui, "yy");
  OpenNote(bench, "b");
  Type(bench.tui, "p:q");
  bench.Press(Event::Return);
  CHECK(Disk(bench, "b.md") == "b\none\n");
  CHECK(Tabs(bench) == "  n ×");
  Type(bench.tui, "x:wq");
  bench.Press(Event::Return);
  CHECK(Disk(bench) == "ne\n");
  CHECK(Tabs(bench).empty());
}

TEST_CASE("tabs: they follow renames, trash and changes from elsewhere") {
  Bench bench("n\n");
  Write(bench, "f/a.md", "a [[n]]\n");
  Write(bench, "f/b.md", "b\n");
  OpenNote(bench, "f/a");
  OpenNote(bench, "f/b");
  bench.Press(Event::CtrlW);
  bench.Press(Event::Escape, 2);
  bench.Press(Event::ArrowLeft);
  Type(bench.tui, "r");
  Name(bench, "g");
  Type(bench.tui, "t");
  CHECK(Tabs(bench) == "  n  a  b ×");
  CHECK(Says(bench, "g/b"));
  // Renaming one note rewrites the link in the tab of another.
  bench
      .Press(Event::Special("\x1b"
                            "1"))
      .Press(Event::F2);
  Name(bench, "main");
  bench.Press(
      Event::Special("\x1b"
                     "2"));
  CHECK(bench.Screen()[0] == "a main");
  std::filesystem::remove(bench.temporary.Path() / "main.md");
  bench.tui->OnEvent(mandua::NotesChangedEvent());
  CHECK(Tabs(bench) == "  a ×  b");
  Click(bench, "▾ g");
  Type(bench.tui, "dy");
  CHECK(Tabs(bench).empty());
}

TEST_CASE("tabs: many of them stay reachable around the one shown") {
  Bench bench("n\n");
  for (int i = 10; i < 30; ++i) {
    Write(bench, "note" + std::to_string(i) + ".md", "x\n");
    OpenNote(bench, "note" + std::to_string(i));
  }
  CHECK(Tabs(bench).starts_with("‹"));
  CHECK(Tabs(bench).find("note29 ×") != std::string::npos);
  bench.Press(kNextTab);
  CHECK(Tabs(bench).starts_with("  n × "));
  CHECK(Tabs(bench).ends_with("›"));
  for (int i = 10; i < 30; ++i) {
    bench.Press(kNextTab);
    CHECK(Tabs(bench).find("note" + std::to_string(i) + " ×") !=
          std::string::npos);
  }
}

TEST_CASE("tabs: they are open again next time, in the panes they had") {
  Bench bench("n\n");
  Write(bench, "b.md", "b\n");
  Write(bench, "c.md", "c\n");
  const auto root = bench.temporary.Path();
  const auto again = [&] {
    bench.tui.reset();
    bench.tui = mandua::MakeTui(*bench.workspace, [] {});
    bench.Frame();
  };
  OpenNote(bench, "b");
  Type(bench.tui, "unsaved ");
  // The terminal went away: nothing is lost.
  again();
  CHECK(Disk(bench, "b.md") == "unsaved b\n");
  CHECK(Tabs(bench) == "  n  b ×");
  CHECK_FALSE(bench.Frame().PixelAt(OnTabs(bench, "n").x, 3).italic);
  // A preview is not kept beside others, but alone it is.
  bench.Press(Event::ArrowDown);
  CHECK(Tabs(bench) == "  n  b  c ×");
  again();
  CHECK(Tabs(bench) == "  n  b ×");
  Type(bench.tui, "ww");
  bench.Press(Event::ArrowDown);
  again();
  CHECK(bench.Frame().PixelAt(34, 3).italic);

  using mandua::PaneLayout;
  mandua::Session split;
  split.layout.kind = PaneLayout::Kind::kColumns;
  split.layout.share = 300;
  split.layout.parts = {{PaneLayout::Kind::kTabs, 500, {}, {"n"}, "n"},
                        {PaneLayout::Kind::kTabs, 500, {}, {"b"}, "b"}};
  split.focused = "b";
  bench.tui.reset();
  mandua::SaveSession(root, split);
  again();
  CHECK(Tabs(bench) == "  n × │  b ×");
  again();
  CHECK(mandua::LoadSession(root) == split);
  OpenNote(bench, "c");
  again();
  split.layout.parts[1].notes = {"b", "c"};
  split.layout.parts[1].shown = split.focused = "c";
  CHECK(mandua::LoadSession(root) == split);
}

TEST_CASE("settings: each one changes at once and is stored") {
  Bench bench("- one\n\n**b**\n");
  bench.Press(Event::Escape, 2);
  // What the desktop stores meanwhile stays.
  auto stored = mandua::LoadSettings(bench.temporary.Path());
  stored.zoom = 5;
  mandua::SaveSettings(bench.temporary.Path(), stored);
  const auto background = [&] {
    return bench.Frame().PixelAt(40, 12).background_color;
  };
  const auto dark = background();
  Type(bench.tui, ",");
  CHECK(Says(bench, "Accent colour"));
  for (int i = 0; i < 11; ++i) {
    bench.Press(Event::Return);
    bench.Press(Event::ArrowDown);
  }
  bench.Press(Event::Escape);
  stored = mandua::LoadSettings(bench.temporary.Path());
  CHECK(stored.zoom == 5);
  CHECK(stored.vim_mode);
  CHECK(stored.light_theme);
  CHECK(stored.accent == "blue");
  CHECK_FALSE(stored.live_preview);
  CHECK(stored.line_numbers);
  CHECK_FALSE(stored.word_wrap);
  CHECK(stored.tab_width == 8);
  CHECK(stored.autosave_ms == 900);
  CHECK_FALSE(stored.sidebar_visible);
  CHECK_FALSE(stored.mouse);
  CHECK_FALSE(stored.auto_sync);
  CHECK(background() != dark);
  CHECK(bench.Screen()[0] == "1 - one");
  // The list only shows for choosing notes.
  bench.Press(Event::Return);
  CHECK_FALSE(Says(bench, " Notes"));
  bench.Press(Event::Escape, 2);
  CHECK(Says(bench, " Notes"));
  bench.Press(Event::CtrlB).Press(Event::Return);
  CHECK(Says(bench, " Notes"));

  // Backwards, by click, and closed by a click outside.
  Command(bench, "Settings");
  bench.Press(Event::ArrowDown, 2).Press(Event::ArrowLeft, 2);
  CHECK(mandua::LoadSettings(bench.temporary.Path()).accent == "orange");
  Click(bench, "Tab width");
  CHECK(mandua::LoadSettings(bench.temporary.Path()).tab_width == 2);
  Click(bench, Pointer{58, 18});
  CHECK_FALSE(Says(bench, "Tab width"));
  Command(bench, "Toggle Light Theme");
  CHECK(background() == dark);
}

namespace {

const Event kSplit = Event::Special("\x1c");
const Event kPreviousPane = Event::Special("\x1b[17;2~");
const Event kSidePreview = Event::Special("\x1bv");

mandua::PaneLayout Leaf(const std::vector<std::string>& notes,
                        const std::string& shown) {
  mandua::PaneLayout leaf;
  leaf.notes = notes;
  leaf.shown = shown;
  return leaf;
}

mandua::PaneLayout Columns(mandua::PaneLayout left, mandua::PaneLayout right) {
  mandua::PaneLayout layout;
  layout.kind = mandua::PaneLayout::Kind::kColumns;
  layout.parts = {std::move(left), std::move(right)};
  return layout;
}

// What quitting stores, by starting again.
mandua::Session Restarted(Bench& bench) {
  bench.tui.reset();
  bench.tui = mandua::MakeTui(*bench.workspace, [] {});
  bench.Frame();
  return mandua::LoadSession(bench.temporary.Path());
}

// Row 5 of a bench with three notes "n", "b" and "c", all open.
void OpenThree(Bench& bench) {
  Write(bench, "b.md", "beta\n");
  Write(bench, "c.md", "gamma\n");
  OpenNote(bench, "b");
  OpenNote(bench, "c");
}

}  // namespace

TEST_CASE("splits: keys split, move between panes and close them") {
  Bench bench("note\n");
  bench.Press(kSplit);
  CHECK(Says(bench, "Open another"));
  OpenThree(bench);
  bench.Press(kSplit);
  CHECK(bench.Screen()[0] == "beta         │gamma");
  CHECK(Tabs(bench) == "  n  b × │  c ×");
  // Typing goes to the new pane; leaving it saves.
  Type(bench.tui, "X");
  bench.Press(Event::F6);
  CHECK(Disk(bench, "c.md") == "Xgamma\n");
  Type(bench.tui, "Y");
  CHECK(bench.Screen()[0] == "Ybeta        │Xgamma");
  bench.Press(kPreviousPane);
  CHECK(Disk(bench, "b.md") == "Ybeta\n");
  // Tabs are those of the pane, and too little room is refused.
  bench.Press(kNextTab);
  CHECK(bench.Screen()[0] == "Ybeta        │Xgamma");
  bench.Press(Event::F6).Press(kSplit);
  CHECK(Says(bench, "no room"));
  Command(bench, "Split Down");
  CHECK(Says(bench, "Ybeta"));
  CHECK(Says(bench, "note"));
  CHECK(Says(bench, "Xgamma"));
  // Panes go away with their last tab, and their neighbour stays.
  bench.Press(Event::CtrlW);
  CHECK(bench.Screen()[0] == "note         │Xgamma");
  bench.Press(Event::CtrlW);
  CHECK(bench.Screen()[0] == "Xgamma");
  bench.Press(Event::CtrlW).Press(Event::F6);
  CHECK(Says(bench, "only one pane"));
}

TEST_CASE("splits: the arrangement is the one of the desktop") {
  Bench bench("note\n");
  OpenThree(bench);
  bench.Press(kSplit);
  mandua::Session wanted{Columns(Leaf({"n", "b"}, "b"), Leaf({"c"}, "c")), "c"};
  CHECK(Restarted(bench) == wanted);
  CHECK(bench.Screen()[0] == "beta         │gamma");
  // Dragging the line resizes, and a double click evens it.
  DragTo(bench, Pointer{45, 9}, Pointer{36, 9});
  CHECK(bench.Screen()[0] == "beta        │gamma");
  DragTo(bench, Pointer{44, 9}, Pointer{58, 9});
  CHECK(bench.Screen()[0] == "beta          │gamma");
  CHECK(Restarted(bench).layout.share == 950);
  Click(bench, Pointer{46, 9});
  Click(bench, Pointer{46, 9});
  CHECK(Restarted(bench) == wanted);
  // A note removed meanwhile leaves its pane empty.
  bench.tui.reset();
  std::filesystem::remove(bench.temporary.Path() / "c.md");
  Restarted(bench);
  CHECK(Restarted(bench) == mandua::Session{Leaf({"n", "b"}, "b"), "b"});
}

TEST_CASE("splits: where two panes do not fit, the focused one shows") {
  Bench bench("note\n");
  OpenThree(bench);
  bench.Press(kSplit);
  const auto narrow = [&] {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(50),
                                        ftxui::Dimension::Fixed(20));
    ftxui::Render(screen, bench.tui->Render());
    return screen.ToString();
  };
  CHECK(narrow().find("gamma") != std::string::npos);
  CHECK(narrow().find("beta") == std::string::npos);
  bench.Press(Event::F6);
  CHECK(narrow().find("beta") != std::string::npos);
  // What is not drawn cannot be clicked.
  Point(bench.tui, {47, 5}, Mouse::Left, Mouse::Pressed);
  CHECK(narrow().find("beta") != std::string::npos);
}

TEST_CASE("splits: a click goes to the pane and acts there") {
  Bench bench("note\n");
  Write(bench, "b.md", "- [ ] task\n\nend\n");
  OpenNote(bench, "b");
  bench.Press(kSplit);
  bench.Press(Event::F6);
  Type(bench.tui, "X");
  Click(bench, "☐");
  CHECK(Disk(bench) == "Xnote\n");
  Type(bench.tui, "Z");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "b.md").find("[x]") != std::string::npos);
  CHECK(Disk(bench).find('Z') == std::string::npos);
  // The wheel turns what is under it and leaves the focus alone.
  Point(bench.tui, {35, 6}, Mouse::WheelDown, Mouse::Pressed);
  Type(bench.tui, "W");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench) == "Xnote\n");
}

TEST_CASE("splits: tabs and notes are dragged to where they are shaded") {
  Bench bench("note\n");
  OpenThree(bench);
  bench.Press(Event::Escape, 2);
  const auto shaded = [&](Pointer at) {
    return bench.Frame().PixelAt(at.x, at.y).background_color ==
           mandua::Colours().selection;
  };
  // Along the tabs: "n b c" becomes "b n c".
  // Pressing "n" shows it, which moves "b" by the width of the cross.
  DragTo(bench, OnTabs(bench, "n"), Pointer{39, 3});
  CHECK(Tabs(bench) == "  b  n ×  c");
  // To the right side, shaded before the button is up.
  Point(bench.tui, OnTabs(bench, "n"), Mouse::Left, Mouse::Pressed);
  Point(bench.tui, {57, 10}, Mouse::Left, Mouse::Moved);
  CHECK(shaded({57, 10}));
  CHECK_FALSE(shaded({33, 10}));
  Point(bench.tui, {45, 9}, Mouse::Left, Mouse::Moved);
  CHECK_FALSE(shaded({45, 9}));
  Point(bench.tui, {57, 10}, Mouse::Left, Mouse::Moved);
  Point(bench.tui, {57, 10}, Mouse::Left, Mouse::Released);
  CHECK_FALSE(shaded({57, 10}));
  CHECK(bench.Screen()[0] == "gamma        │note");
  // A note of the list joins the pane it is dropped on, and is not opened
  // before: the tab of the preview would be lost.
  Write(bench, "d.md", "delta\n");
  DragTo(bench, Pointer{3, 7}, Pointer{38, 9});
  CHECK(bench.Screen()[0] == "delta        │note");
  CHECK(Restarted(bench).layout ==
        Columns(Leaf({"b", "c", "d"}, "d"), Leaf({"n"}, "n")));
  // The only tab of a pane cannot split it, but can leave it.
  DragTo(bench, Pointer{48, 3}, Pointer{57, 14});
  CHECK(bench.Screen()[0] == "delta        │note");
  DragTo(bench, Pointer{48, 3}, Pointer{38, 9});
  CHECK(bench.Screen()[0] == "note");
  CHECK(Restarted(bench).layout == Leaf({"b", "c", "d", "n"}, "n"));
}

TEST_CASE("splits: what happens to notes shows in every pane") {
  Bench bench("note\n");
  Write(bench, "f/b.md", "to [[n]]\n");
  OpenNote(bench, "b");
  bench.Press(kSplit).Press(Event::F6).Press(Event::F2);
  Name(bench, "main");
  CHECK(bench.Screen()[0] == "note         │to main");
  Write(bench, "f/b.md", "elsewhere\n");
  CHECK(bench.Screen()[0] == "note         │elsewhere");
  std::filesystem::remove(bench.temporary.Path() / "f/b.md");
  bench.tui->OnEvent(mandua::NotesChangedEvent());
  CHECK(bench.Screen()[0] == "note");
}

TEST_CASE("splits: a folder is trashed with the notes of several panes") {
  Bench bench("note\n");
  Write(bench, "f/b.md", "beta\n");
  Write(bench, "f/c.md", "gamma\n");
  OpenNote(bench, "b");
  OpenNote(bench, "c");
  bench.Press(kSplit).Press(Event::Escape, 2).Press(Event::ArrowLeft);
  Type(bench.tui, "dy");
  CHECK(Tabs(bench) == "  n ×");
  CHECK(bench.Screen()[0] == "note");
}

TEST_CASE("side preview: it follows typing and can be clicked") {
  Bench bench("**b**\n\n- [ ] t\n");
  bench.Press(kSidePreview);
  // Too narrow for columns, so it is below.
  CHECK(bench.Screen()[0] == "**b**");
  CHECK(Says(bench, "├───────────────────────────┤"));
  Type(bench.tui, "new ");
  const auto screen = bench.Screen();
  CHECK(std::count_if(screen.begin(), screen.end(), [](const auto& row) {
          return row.starts_with("new ");
        }) == 2);
  Command(bench, "Toggle Sidebar");
  auto wide = bench.Frame();
  CHECK(wide.PixelAt(29, 8).character == "│");
  Click(bench, Pointer{32, 7});
  CHECK(Disk(bench) == "new **b**\n\n- [x] t\n");
  bench.Press(kSidePreview);
  CHECK(bench.Frame().PixelAt(29, 8).character != "│");
}

TEST_CASE("side preview: it shows the part being worked on") {
  std::string body;
  for (int i = 100; i < 200; ++i) body += "line " + std::to_string(i) + "\n\n";
  Bench bench(body);
  bench.Press(kSidePreview);
  const auto times = [&](const std::string& wanted) {
    int count = 0;
    const auto screen = bench.Frame();
    for (int y = 5; y < 16; ++y) {
      std::string row;
      for (int x = 32; x < 40; ++x) row += screen.PixelAt(x, y).character;
      count += row == wanted ? 1 : 0;
    }
    return count;
  };
  CHECK(times("line 100") == 2);
  bench.Press(Event::Special("\x1b[1;5F"));
  bench.Frame();
  CHECK(times("line 199") == 2);
  bench.Press(Event::ArrowUp, 100);
  bench.Frame();
  CHECK(times("line 150") + times("line 149") >= 3);
}

TEST_CASE("files are picked from folders and inserted") {
  Bench bench("start \n");
  TemporaryDirectory outside;
  const auto root = std::filesystem::canonical(outside.Path());
  std::filesystem::create_directories(root / "in side" / "deep");
  std::ofstream(root / "in side" / "my report.pdf") << "report";
  std::ofstream(root / "in side" / ".secret") << "s";
  std::ofstream(root / "photo.png") << "png";
  bench.Press(Event::End);
  setenv("MANDUA_FILES", root.c_str(), 1);
  Command(bench, "Insert File...");
  CHECK(Says(bench, "in side/"));
  CHECK(Says(bench, "photo.png"));
  CHECK(Says(bench, "3 B"));
  Type(bench.tui, "side");
  CHECK_FALSE(Says(bench, "photo.png"));
  bench.Press(Event::Return);
  CHECK(Says(bench, "my report.pdf"));
  CHECK_FALSE(Says(bench, ".secret"));
  Type(bench.tui, ".s");
  CHECK(Says(bench, ".secret"));
  bench.Press(Event::Backspace, 2).Press(Event::Backspace);
  CHECK(Says(bench, "photo.png"));
  // Coming back, the folder left is selected.
  bench.Press(Event::Return);
  Type(bench.tui, "report");
  bench.Press(Event::Return);
  CHECK(bench.Saved() == "start [my-report.pdf](assets/my-report.pdf)\n");
  CHECK(Bytes(bench.temporary.Path() / "assets/my-report.pdf") == "report");
  // A pasted path, in the folder used last.
  Command(bench, "Insert File...");
  CHECK(Says(bench, "deep/"));
  bench.Paste((root / "photo.png").string());
  bench.Press(Event::Return);
  CHECK(bench.Saved().find("![") != std::string::npos);
  // What cannot be read is reported, and nothing is written.
  const auto before = bench.Saved();
  Command(bench, "Insert File...");
  std::filesystem::remove(root / "photo.png");
  Type(bench.tui, "photo");
  bench.Press(Event::Return);
  CHECK(Says(bench, "Not a file"));
  bench.Press(Event::Escape);
  CHECK(bench.Saved() == before);
  unsetenv("MANDUA_FILES");
}

TEST_CASE("terminal: Esc first stops editing and then leaves the note") {
  using Shape = ftxui::Screen::Cursor::Shape;
  Bench bench("one\ntwo\n");
  CHECK(Draw(bench.tui).find("EDIT") != std::string::npos);
  Type(bench.tui, "X");
  bench.Press(Event::Escape);
  CHECK(Bytes(bench.temporary.Path() / "n.md") == "Xone\ntwo\n");
  CHECK(Draw(bench.tui).find("NAVIGATE") != std::string::npos);
  auto cursor = bench.Frame().cursor();
  CHECK(cursor.shape == Shape::BlockBlinking);

  // The cursor moves and selects, and plain keys change nothing.
  bench.Press(Event::ArrowDown);
  CHECK(bench.Frame().cursor().y == cursor.y + 1);
  Type(bench.tui, "dq ");
  bench.Press(Event::Backspace).Press(Event::Delete).Press(Event::Tab);
  CHECK(Draw(bench.tui).find("Press i to edit") != std::string::npos);
  CHECK(bench.Saved() == "Xone\ntwo\n");
  bench.Press(Event::Home).Press(kShiftRight, 2).Press(Event::CtrlC);
  CHECK(bench.copied == "tw");
  // The first Esc drops the selection.
  bench.Press(Event::Escape);
  CHECK(Draw(bench.tui).find("NAVIGATE") != std::string::npos);

  Type(bench.tui, "iY");
  CHECK(bench.Saved() == "Xone\ntwYo\n");
  bench.Press(Event::Escape).Press(Event::Return);
  Type(bench.tui, "Z");
  CHECK(bench.Saved() == "Xone\ntwYZo\n");
  // Finding returns to the mode it started in.
  bench.Press(Event::Escape).Press(Event::CtrlF);
  Type(bench.tui, "one");
  bench.Press(Event::Escape);
  Type(bench.tui, "x");
  CHECK(bench.Saved() == "Xone\ntwYZo\n");

  bench.Press(Event::Escape, 2);
  CHECK(bench.Frame().cursor().shape == Shape::Hidden);
  // The next time starts editing.
  bench.Press(Event::Return);
  CHECK(bench.Frame().cursor().shape == Shape::BarBlinking);
}

TEST_CASE("terminal: a click while navigating only moves the cursor") {
  Bench bench("one two\n");
  bench.Press(Event::Escape);
  Click(bench, "two");
  Type(bench.tui, "x");
  CHECK(bench.Saved() == "one two\n");
  Type(bench.tui, "iX");
  CHECK(bench.Saved() == "one Xtwo\n");
}

TEST_CASE("terminal: a read-only note is left with one Esc") {
  Bench bench("\xff\n");
  Type(bench.tui, "i");
  CHECK(Draw(bench.tui).find("not a text note") != std::string::npos);
  bench.Press(Event::Escape);
  CHECK(bench.Frame().cursor().shape == ftxui::Screen::Cursor::Shape::Hidden);
}

TEST_CASE("the top row tells the folder and how it is") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  auto places = mandua::CurrentPlaces();
  places.shown_notes = "/home/ana/notes";
  places.shown_home = "/home/ana";
  mandua::SetPlaces(places);
  mandua::sync::AutoStatus status;
  status.finished = true;
  std::string label = "On this computer only";
  int asked = 0;
  mandua::TuiHost host;
  host.status = [&] {
    return label;
  };
  host.sync = [&] {
    return status;
  };
  host.request = [&] {
    ++asked;
  };
  const auto tui = mandua::MakeTui(workspace, [] {}, host);
  Draw(tui);
  auto shown = Draw(tui);
  CHECK(shown.find("~/notes") != std::string::npos);
  CHECK(shown.find("On this computer only") != std::string::npos);
  tui->OnEvent(ftxui::Event::Character('s'));
  CHECK(asked == 0);
  CHECK(Draw(tui).find("connection code") != std::string::npos);
  tui->OnEvent(ftxui::Event::Escape);

  label = "Synced just now";
  status.state = mandua::sync::AutoState::kIdle;
  shown = Draw(tui);
  CHECK(shown.find("Synced just now") != std::string::npos);
  tui->OnEvent(ftxui::Event::Character('s'));
  CHECK(asked == 1);
}

namespace {

// Leaves the editor for the formatted view.
void Read(Bench& bench) {
  bench.Press(Event::Escape, 2).Press(Event::Character('p'));
}

std::string Joined(const std::vector<std::string>& rows) {
  std::string all;
  for (const auto& row : rows) all += row + "\n";
  return all;
}

}  // namespace

TEST_CASE("diagrams: they are drawn where notes are read") {
  Bench bench(
      "# Plan\n\n```mermaid\nflowchart LR\n  A[One] --> B[Two]\n```\n\nend\n");
  Read(bench);
  auto shown = Joined(bench.Screen());
  CHECK(shown.find("One") != std::string::npos);
  CHECK(shown.find("\u250c") != std::string::npos);
  CHECK(shown.find("flowchart") == std::string::npos);
  CHECK(shown.find("end") != std::string::npos);
}

TEST_CASE("diagrams: broken ones show their source and why") {
  Bench bench("```mermaid\nflowchart LR\n  A[ --> B\n```\n");
  Read(bench);
  const auto shown = Joined(bench.Screen());
  CHECK(shown.find("flowchart LR") != std::string::npos);
  CHECK(shown.find("Not a valid diagram") != std::string::npos);
}

TEST_CASE("diagrams: they open whole, to move around") {
  std::string wide = "sequenceDiagram\n";
  for (char c = 'A'; c < 'H'; ++c) {
    wide += std::string("  Person") + c + "->>Person" +
            static_cast<char>(c + 1) + ": a long message\n";
  }
  Bench bench("```mermaid\n" + wide +
              "```\n\n```mermaid\npie\n  \"Q\" : 1\n```\n");
  Read(bench);
  bench.tui->OnEvent(Event::Character('z'));
  auto shown = Joined(bench.Screen());
  CHECK(shown.find("PersonA") != std::string::npos);
  CHECK(shown.find("PersonH") == std::string::npos);
  for (int i = 0; i < 200; ++i) bench.tui->OnEvent(Event::ArrowRight);
  shown = Joined(bench.Screen());
  CHECK(shown.find("PersonA") == std::string::npos);
  CHECK(shown.find("PersonH") != std::string::npos);
  // It stops at the edge, so one step back is seen at once.
  bench.tui->OnEvent(Event::ArrowLeft);
  CHECK(Joined(bench.Screen()) != shown);

  bench.tui->OnEvent(Event::Tab);
  CHECK(Joined(bench.Screen()).find("Q") != std::string::npos);
  bench.tui->OnEvent(Event::Tab);
  CHECK(Joined(bench.Screen()).find("PersonA") != std::string::npos);
  bench.tui->OnEvent(Event::Escape);
  // It is cut there, not squeezed.
  shown = Joined(bench.Screen());
  CHECK(shown.find("Wider than") != std::string::npos);
  CHECK(shown.find("│ PersonA │") != std::string::npos);
  bench.tui->OnEvent(Event::Character('p'));
  CHECK(Joined(bench.Screen()).find("sequenceDiagram") != std::string::npos);
}
