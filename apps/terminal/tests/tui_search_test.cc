#include <string>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>

#include "bench.h"

namespace mandua::testing {
namespace {

std::string Long(const std::string& last) {
  std::string body;
  for (int i = 1; i <= 100; ++i) body += "l" + std::to_string(i) + "\n";
  return body + last + "\n";
}

// What is beside the field of the search.
std::string Heading(const Bench& bench) {
  const auto screen = bench.Frame();
  std::string row;
  for (int x = 1; x < 31; ++x) row += screen.PixelAt(x, 3).character;
  return row;
}

}  // namespace

TEST_CASE("searching: words at the end of a long note open there, to type") {
  Bench bench("n\n");
  Write(bench, "trips/Salta.md", Long("the old camión"));
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "/old camion");
  CHECK(Sidebar(bench) == Rows{" Salta  trips", "   the old camión"});
  CHECK(Heading(bench).ends_with(" 1 note "));
  // Nothing opens until it is chosen.
  CHECK(bench.Screen()[0] == "n");
  bench.Press(Event::Return);
  Type(bench.tui, "X");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "trips/Salta.md") == Long("the Xold camión"));
  CHECK(Says(bench, "the Xold camión"));
  // The line found is no longer so.
  CHECK(Sidebar(bench) == Rows{" No matching notes"});
}

TEST_CASE("searching: each line is chosen by the arrows or by a click") {
  Bench bench("n\n");
  Write(bench, "a.md", "one red\n\ntwo red\nred 3\nred 4\nred 5\n");
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "/red");
  CHECK(Sidebar(bench) ==
        Rows{" a", "   one red", "   two red", "   red 3", "   2 more lines"});
  bench.Press(Event::ArrowDown, 2).Press(Event::Return);
  Type(bench.tui, "X");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "a.md") == "one red\n\ntwo Xred\nred 3\nred 4\nred 5\n");
  // One less has the word now, and the last row leads to the first left out.
  Click(bench, "1 more line");
  Type(bench.tui, "Y");
  // The row below the name, as the note has the same words.
  Click(bench, Pointer{6, 6});
  Type(bench.tui, "Z");
  bench.Press(Event::CtrlS);
  CHECK(Disk(bench, "a.md") == "one Zred\n\ntwo Xred\nred 3\nred 4\nYred 5\n");
}

TEST_CASE("searching: it begins at the top, and the folders come back") {
  Bench bench("n\n");
  for (int i = 10; i < 40; ++i) {
    Write(bench, "f/" + std::to_string(i) + ".md", "word\n");
  }
  Write(bench, "shut/in.md", "x\n");
  bench.Press(Event::Escape, 2);
  Click(bench, "▾ shut");
  bench.Press(Event::ArrowDown, 30);
  bench.Press(Event::ArrowUp, 3);
  const auto before = Sidebar(bench);
  const auto note = bench.Screen()[0];
  REQUIRE(before[0] != " ▾ f");
  Type(bench.tui, "/word");
  CHECK(Sidebar(bench)[0].starts_with(" 10 "));
  CHECK(Heading(bench).ends_with(" 30 notes "));
  Type(bench.tui, "s");
  CHECK(Sidebar(bench) == Rows{" No matching notes"});
  bench.Press(Event::Escape);
  CHECK(Sidebar(bench) == before);
  CHECK(bench.Screen()[0] == note);
  // Also by taking away what was typed.
  Type(bench.tui, "/w");
  CHECK(Sidebar(bench) != before);
  bench.Press(Event::Backspace);
  CHECK(Sidebar(bench) == before);
}

TEST_CASE("searching: notes found are marked once, whatever their lines") {
  Bench bench("n\n");
  for (const char* name : {"a", "b"}) {
    Write(bench, std::string(name) + ".md", "red\nred\n");
  }
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "/red");
  bench.Press(Event::Return).Press(Event::Escape, 2);
  Type(bench.tui, "  ");
  CHECK(Says(bench, "2 selected"));
  Type(bench.tui, "d");
  CHECK(Says(bench, "2 notes moved to the trash"));
}

TEST_CASE("searching: Quick Open leads to what it does not show") {
  Bench bench("n\n");
  for (int i = 10; i < 35; ++i) {
    Write(bench, std::to_string(i) + ".md", "the word\n");
  }
  bench.Press(Event::CtrlP);
  Type(bench.tui, "word");
  // The last is for creating a note.
  bench.Press(Event::ArrowUp, 2);
  CHECK(Says(bench, "There are more: see all in the list"));
  bench.Press(Event::Return);
  CHECK(Heading(bench).ends_with(" 25 notes "));
  CHECK(Sidebar(bench)[1] == "   the word");
  bench.Press(Event::Escape);
  CHECK(bench.Screen()[0] == "n");
}

}  // namespace mandua::testing
