#include <filesystem>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>

#include "bench.h"

namespace mandua::testing {
namespace {

const Event kFollow = Event::Special("\x1d");

// Lines with a number, and another one among them.
std::string Long(const std::string& name, const std::string& line) {
  std::string body;
  for (int i = 1; i <= 80; ++i) {
    body += i == 50 ? line + "\n" : name + std::to_string(i) + "\n";
  }
  return body;
}

// Goes to line 50, on its link.
void ToLink(Bench& bench) {
  bench.Press(kCtrlHome).Press(Event::ArrowDown, 49);
}

// The line where typing goes, found by typing there.
std::string Typed(Bench& bench, const std::string& name) {
  Type(bench.tui, "X");
  bench.Press(Event::CtrlS);
  const auto text = Disk(bench, name);
  bench.Press(Event::Backspace).Press(Event::CtrlS);
  const auto at = text.find('X');
  if (at == std::string::npos) return "";
  const auto begin = text.rfind('\n', at) + 1;
  return text.substr(begin, text.find('\n', at) - begin);
}

// A chain of notes, by links: n, b and c.
struct Chain : Bench {
  Chain() : Bench(Long("n", "[[b]]")) {
    Write(*this, "b.md", Long("b", "[[c]]"));
    Write(*this, "c.md", "c1\nc2\nc3\n");
    ToLink(*this);
    Press(kFollow);
    ToLink(*this);
    Press(kFollow).Press(Event::ArrowDown, 2);
    REQUIRE(Typed(*this, "c.md") == "Xc3");
  }
};

}  // namespace

TEST_CASE("back and forward: two links, back to their lines and forward") {
  Chain bench;
  bench.Press(kBack);
  CHECK(Says(bench, "b49"));
  CHECK(Typed(bench, "b.md") == "[[Xc]]");
  bench.Press(kBack);
  CHECK(Typed(bench, "n.md") == "[[Xb]]");
  bench.Press(kBack);
  CHECK(Says(bench, "Nothing to go back"));
  CHECK(Typed(bench, "n.md") == "[[Xb]]");
  bench.Press(kForward, 2);
  CHECK(Typed(bench, "c.md") == "Xc3");
  bench.Press(kForward);
  CHECK(Says(bench, "Nothing to go forw"));
  // The tabs keep their other keys.
  bench.Press(kPreviousTab);
  CHECK(Typed(bench, "b.md") == "[[Xc]]");
}

TEST_CASE("back and forward: closed, renamed and deleted notes") {
  Chain bench;
  Command(bench, "Close Other Tabs");
  CHECK(Tabs(bench) == "  c ×");
  // Lines above it that came meanwhile do not matter.
  Write(bench, "b.md", "new\nnew\n" + Long("b", "[[c]]"));
  bench.Press(kBack);
  CHECK(Typed(bench, "b.md") == "[[Xc]]");
  bench.Press(Event::F2);
  Name(bench, "f/other");
  bench.Press(kForward).Press(kBack);
  CHECK(Typed(bench, "f/other.md") == "[[Xc]]");
  // Links to it were written again, in the same line.
  Command(bench, "Move to Trash");
  Command(bench, "Quick Open");
  Type(bench.tui, "c");
  bench.Press(Event::Return).Press(kBack);
  CHECK(Typed(bench, "n.md") == "X[[other]]");
}

TEST_CASE("back and forward: results, headings, tabs and the tasks") {
  Bench bench("first\n[[#Far]]\n" + Long("n", "## Far"));
  Write(bench, "z.md", Long("z", "the quince"));
  bench.Press(Event::ArrowDown);
  // To a heading of the same note.
  bench.Press(kFollow);
  CHECK(Typed(bench, "n.md") == "X## Far");
  // To a result of the search.
  OpenNote(bench, "quince");
  CHECK(Typed(bench, "z.md") == "the Xquince");
  bench.Press(kBack);
  CHECK(Typed(bench, "n.md") == "X## Far");
  bench.Press(kBack);
  CHECK(Typed(bench, "n.md") == "[[X#Far]]");
  bench.Press(kForward, 2);
  CHECK(Typed(bench, "z.md") == "the Xquince");
  // To another tab.
  bench.Press(kPreviousTab).Press(kBack);
  CHECK(Typed(bench, "z.md") == "the Xquince");
  // From the tasks, to the note below them.
  bench.Frame();
  bench.Press(Event::CtrlG);
  CHECK_FALSE(Says(bench, "the quince"));
  bench.Press(kBack);
  CHECK(Says(bench, "the quince"));
  // Also without editing, after another note took its tab.
  Write(bench, "a.md", "other\n");
  bench.Press(Event::ArrowUp, 2);
  CHECK(Says(bench, "other"));
  bench.Press(kBack);
  CHECK(Says(bench, "the quince"));
}

TEST_CASE("back and forward: notes passed by in the list do not count") {
  Bench bench("one\ntwo\n");
  for (const char* name : {"o", "p", "q"}) {
    Write(bench, std::string(name) + ".md", std::string(name) + " text\n");
  }
  bench.Press(Event::ArrowDown).Press(Event::Escape, 2);
  bench.Press(Event::ArrowDown, 3);
  CHECK(Says(bench, "q text"));
  bench.Press(kBack);
  CHECK(bench.Screen()[1] == "two");
  bench.Press(kForward);
  CHECK(Says(bench, "q text"));
}

TEST_CASE("back and forward: what was being read, also formatted") {
  std::string body;
  for (int i = 10; i < 99; ++i) body += "para" + std::to_string(i) + "\n\n";
  Bench bench(body);
  Write(bench, "z.md", "z text\n");
  Read(bench);
  bench.Frame();
  for (int i = 0; i < 3; ++i) bench.Press(Event::PageDown).Frame();
  const auto read = bench.Screen();
  CHECK(read[0] != "para10");
  OpenNote(bench, "z");
  bench.Press(Event::Escape, 2);
  CHECK(Says(bench, "z text"));
  // Its tab was taken by the other note.
  bench.Press(kBack);
  CHECK(Joined(bench.Screen()).find(read[4]) != std::string::npos);
}

}  // namespace mandua::testing
