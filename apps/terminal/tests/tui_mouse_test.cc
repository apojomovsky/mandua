#include <random>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/screen/screen.hpp>

#include "mandua/settings.h"

#include "bench.h"
#include "terminal/tui.h"
#include "test_directory.h"

namespace mandua::testing {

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

TEST_CASE("mouse: headings and backlinks open at their place") {
  Bench bench("see [[other#the-place]] now\n");
  std::string body = "# Other\n\n";
  for (int i = 0; i < 80; ++i) body += "word " + std::to_string(i) + "\n\n";
  body += "to [[n]] back\n\n";
  for (int i = 0; i < 80; ++i) body += "more " + std::to_string(i) + "\n\n";
  body += "## The place\n\n";
  for (int i = 0; i < 80; ++i) body += "last " + std::to_string(i) + "\n\n";
  Write(bench, "other.md", body);
  Click(bench, "the-place]]", true);
  Where(bench, "The place");
  bench.Press(Event::Escape, 2);

  // The formatted text goes there too.
  Click(bench, " n");
  Type(bench.tui, "p");
  const auto link = Where(bench, "other#the-place");
  Click(bench, link);
  Where(bench, "The place");
  Where(bench, "last 0");

  Click(bench, " n");
  Type(bench.tui, "l");
  Click(bench, "other: ");
  Where(bench, "[[n]] back");
  // The cursor is there too.
  Type(bench.tui, "X");
  bench.Press(Event::Escape, 2);
  CHECK(Disk(bench, "other.md").find("\nXto [[n]] back") != std::string::npos);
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

}  // namespace mandua::testing
