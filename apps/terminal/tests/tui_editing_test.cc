#include <algorithm>
#include <chrono>
#include <random>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/screen.hpp>

#include "bench.h"

namespace mandua::testing {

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

TEST_CASE(
    "terminal: wrapped tasks and numbered items continue under their text") {
  Bench bench(
      "\n- [ ] one two three four five six\n"
      "1. one two three four five six\n"
      "10. one two three four five six\n");
  auto rows = bench.Screen();
  CHECK(rows[1] == "☐ one two three four five");
  CHECK(rows[2] == "  six");
  CHECK(rows[3] == "1. one two three four five");
  CHECK(rows[4] == "   six");
  CHECK(rows[5] == "10. one two three four");
  CHECK(rows[6] == "    five six");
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
  CHECK(Says(bench, "Copied"));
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
  // The first one has nothing to go below.
  CHECK(bench.Saved() == "- [x] one\n- [ ] two\n\n");
  bench.Press(kCtrlHome).Press(Event::ArrowDown).Press(Event::Tab);
  CHECK(bench.Saved() == "- [x] one\n  - [ ] two\n\n");
  bench.Press(Event::TabReverse);
  CHECK(bench.Saved() == "- [x] one\n- [ ] two\n\n");
  bench.Press(Event::Home).Press(Event::Backspace);
  CHECK(bench.Saved() == "- [x] one\ntwo\n\n");
  bench.Press(Event::CtrlZ);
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

TEST_CASE("terminal: matches are replaced one by one or all at once") {
  const std::string before = "Río a río\r\nRÍO [x](río.md)\n";
  Bench bench(before);
  // The row stays open while it saves itself.
  const auto saved = [&bench] {
    bench.Press(mandua::AutosaveEvent());
    return Bytes(bench.temporary.Path() / "n.md");
  };
  bench.Press(Event::Special("\x1bh"));
  Type(bench.tui, "río");
  bench.Press(Event::Tab);
  Type(bench.tui, "a\\1");
  CHECK(Draw(bench.tui).find("Replace with: a\\1") != std::string::npos);
  // One, and on to the next.
  bench.Press(Event::Return);
  CHECK(saved() == "a\\1 a río\r\nRÍO [x](río.md)\n");
  bench.Press(Event::Return);
  CHECK(saved() == "a\\1 a a\\1\r\nRÍO [x](río.md)\n");
  bench.Press(Event::Escape).Press(Event::CtrlZ);
  CHECK(saved() == "a\\1 a río\r\nRÍO [x](río.md)\n");
  bench.Press(Event::CtrlZ);
  CHECK(saved() == before);
  // All, with what was typed before.
  bench.Press(Event::Special("\x1bh"))
      .Press(Event::Special("\x1b"
                            "a"));
  CHECK(saved() == "a\\1 a a\\1\r\na\\1 [x](a\\1.md)\n");
  CHECK(Draw(bench.tui).find("4 replaced") != std::string::npos);
  bench.Press(
      Event::Special("\x1b"
                     "a"));
  CHECK(Draw(bench.tui).find("Not found") != std::string::npos);
  bench.Press(Event::Escape).Press(Event::CtrlZ);
  CHECK(saved() == before);
}

TEST_CASE("terminal: notes save themselves after a pause") {
  Bench bench("a", "autosave_ms=500\n");
  // It waits for midnight, when what is due changes.
  CHECK(bench.scheduled > 500);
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

TEST_CASE("terminal: typing without a pause does not put off saving") {
  Bench bench("a", "autosave_ms=4900\n");
  Type(bench.tui, "b");
  CHECK(bench.scheduled == 4900);
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  Type(bench.tui, "c");
  CHECK(bench.scheduled <= 4800);
  bench.Press(mandua::AutosaveEvent());
  Type(bench.tui, "d");
  CHECK(bench.scheduled == 4900);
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

TEST_CASE("terminal: a program has colours while editing and when read") {
  Bench bench("```py\nif a:\n  x = 'b' # c\n```\n");
  const auto colour = [&](const std::string& word) {
    const auto at = Where(bench, word);
    return bench.Frame().PixelAt(at.x, at.y).foreground_color;
  };
  for (int round = 0; round < 2; ++round) {
    CHECK(colour("if a") == Colours().code_keyword);
    CHECK(colour("a:") == Colours().code);
    CHECK(colour("'b'") == Colours().code_string);
    CHECK(colour("# c") == Colours().muted);
    bench.Press(Event::Special("\x1bp"));
  }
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

TEST_CASE("terminal: the mode stands out while typing") {
  Bench bench("one two\n");
  auto screen = bench.Frame();
  const auto colour_of = [&screen](const std::string& word) {
    for (int y = 0; y < screen.dimy(); ++y) {
      for (int x = 0; x + std::ssize(word) <= screen.dimx(); ++x) {
        std::string there;
        for (int i = 0; i < std::ssize(word); ++i) {
          there += screen.PixelAt(x + i, y).character;
        }
        if (there == word) return screen.PixelAt(x, y).foreground_color;
      }
    }
    FAIL("not on the screen: " << word);
    return ftxui::Color();
  };
  CHECK(colour_of("EDIT") != colour_of("Saved"));
}

TEST_CASE("terminal: keys are all written the same way") {
  Bench bench("one two\n");
  const std::string screen = Plain(bench.Frame());
  CHECK(screen.find("^P") != std::string::npos);
  CHECK(screen.find("Ctrl+") == std::string::npos);
}

}  // namespace mandua::testing
