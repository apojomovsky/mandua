#include <algorithm>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>

#include "bench.h"

namespace mandua::testing {
namespace {

const std::string kFlow = "```mermaid\nflowchart LR\n  A[One] --> B[Two]\n```";
const std::string kNote = "top\n" + kFlow + "\nend\n";

bool Shows(const Bench& bench, const std::string& wanted) {
  const auto rows = bench.Screen();
  return std::any_of(rows.begin(), rows.end(), [&](const std::string& row) {
    return row.find(wanted) != std::string::npos;
  });
}

// Row of the note in which something is, or -1.
int RowOf(const Bench& bench, const std::string& wanted) {
  const auto rows = bench.Screen();
  for (std::size_t i = 0; i < rows.size(); ++i) {
    if (rows[i].find(wanted) != std::string::npos) return static_cast<int>(i);
  }
  return -1;
}

}  // namespace

TEST_CASE("in place: a diagram stands for its lines until the cursor enters") {
  Bench bench(kNote);
  CHECK(Shows(bench, "\u250c"));
  CHECK(Shows(bench, "One"));
  CHECK_FALSE(Shows(bench, "```"));
  CHECK(bench.Screen()[0] == "top");
  // The lines, and the drawing below them.
  bench.Press(Event::ArrowDown);
  CHECK(bench.Screen()[1] == "```mermaid");
  CHECK(bench.Screen()[4] == "```");
  CHECK(RowOf(bench, "\u250c") == 5);
  Type(bench.tui, "X");
  CHECK(bench.Saved() == "top\nX" + kFlow + "\nend\n");
}

TEST_CASE("in place: keys enter from both sides and leave again") {
  Bench bench(kNote);
  bench.Press(kCtrlEnd).Press(Event::ArrowUp);
  CHECK_FALSE(Shows(bench, "```"));
  const int end = RowOf(bench, "end");
  // What is above it is the last line.
  bench.Press(Event::ArrowUp);
  CHECK(bench.Screen()[static_cast<std::size_t>(end)] == "```");
  Type(bench.tui, "X");
  CHECK(Disk(bench) == kNote);
  CHECK(bench.Saved() ==
        "top\n" + kFlow.substr(0, kFlow.size() - 3) + "X```\nend\n");
  bench.Press(Event::CtrlZ);
  // Down from the last line jumps over the drawing below it.
  bench.Press(Event::ArrowDown);
  CHECK_FALSE(Shows(bench, "```"));
  Type(bench.tui, "Y");
  CHECK(bench.Saved() == "top\n" + kFlow + "\nYend\n");
}

TEST_CASE("in place: the row with the cursor stays where it is") {
  Bench bench("a\nb\nc\nd\ne\nf\n" + kFlow + "\ng\nh\ni\nj\nk\nl\nm\nn\n");
  bench.Press(kCtrlEnd).Press(Event::ArrowUp, 8);
  const int before = RowOf(bench, "g");
  REQUIRE(before > 0);
  bench.Press(Event::ArrowUp);
  CHECK(bench.Screen()[static_cast<std::size_t>(before)] == "```");
  const int below = RowOf(bench, "g");
  bench.Press(Event::ArrowDown);
  if (below >= 0) CHECK(RowOf(bench, "g") == below);
  Type(bench.tui, "X");
  CHECK(Shows(bench, "Xg"));
}

TEST_CASE("in place: a click goes inside, and Ctrl shows it whole") {
  Bench bench(kNote);
  Click(bench, "One");
  CHECK(bench.Screen()[1] == "```mermaid");
  bench.Press(kCtrlEnd);
  Click(bench, "One", true);
  CHECK(Says(bench, "Diagram 1 of 1"));
}

TEST_CASE("in place: dragging over it takes all its lines") {
  Bench bench(kNote);
  DragTo(bench, Where(bench, "top"), Where(bench, "One"));
  bench.Press(Event::CtrlC);
  CHECK(bench.copied == "top\n" + kFlow);
}

TEST_CASE("in place: erasing beside it only goes inside") {
  Bench bench(kNote);
  bench.Press(Event::End).Press(Event::Delete);
  CHECK(Shows(bench, "```mermaid"));
  CHECK(bench.Saved() == kNote);
  bench.Press(kCtrlEnd).Press(Event::ArrowUp).Press(Event::Backspace);
  CHECK(Shows(bench, "```mermaid"));
  CHECK(bench.Saved() == kNote);
  // An empty line goes away as anywhere.
  Bench empty("top\n" + kFlow + "\n\nend\n");
  empty.Press(kCtrlEnd).Press(Event::ArrowUp, 2).Press(Event::Backspace);
  CHECK(empty.Saved() == kNote);
}

TEST_CASE("in place: the last drawing stays while the source is broken") {
  Bench bench(kNote);
  bench.Press(Event::ArrowDown, 3).Press(Event::End);
  REQUIRE(Shows(bench, "\u250c"));
  Type(bench.tui, " --> C[");
  CHECK(Shows(bench, "\u250c"));
  CHECK(Says(bench, "Not a valid diagram"));
  // From outside, the source and the reason.
  bench.Press(kCtrlHome);
  CHECK_FALSE(Shows(bench, "\u250c"));
  CHECK(Shows(bench, "flowchart LR"));
  CHECK(Says(bench, "Not a valid diagram"));
}

TEST_CASE("in place: plain source and quotes have no drawings") {
  Bench plain(kNote, "live_preview=off\n");
  CHECK(plain.Screen()[1] == "```mermaid");
  CHECK_FALSE(Shows(plain, "\u250c"));
  Bench quoted("a\n\n> ```mermaid\n> flowchart LR\n> A --> B\n> ```\n");
  CHECK_FALSE(Shows(quoted, "\u250c"));
}

TEST_CASE("in place: notes of nothing but diagrams can be scrolled") {
  std::string body = kFlow;
  for (int i = 0; i < 6; ++i) body += "\n" + kFlow;
  for (const auto* settings : {"", "line_numbers=on\n", "vim=on\n"}) {
    Bench bench(body, settings);
    for (const auto& key :
         {Event::PageDown, Event::PageUp, Event::ArrowDown, Event::ArrowUp}) {
      for (int i = 0; i < 40; ++i) {
        bench.Press(key);
        CHECK(Shows(bench, "\u250c"));
      }
    }
    bench.Press(Event::Escape, 3);
    for (const auto& key : {Event::PageDown, Event::PageUp}) {
      for (int i = 0; i < 12; ++i) {
        bench.Press(key);
        CHECK(Shows(bench, "\u250c"));
      }
    }
    CHECK(Disk(bench) == body);
  }
}

TEST_CASE("in place: one that is too wide says so") {
  std::string wide = "```mermaid\nsequenceDiagram\n";
  for (char c = 'A'; c < 'H'; ++c) {
    wide += std::string("  ") + c + "->>" + static_cast<char>(c + 1) + ": hi\n";
  }
  Bench bench("a\n" + wide + "```\n");
  CHECK(Shows(bench, "Wider than this window"));
}

}  // namespace mandua::testing
