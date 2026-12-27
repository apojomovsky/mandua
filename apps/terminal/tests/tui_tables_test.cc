#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>

#include "bench.h"

namespace mandua::testing {
namespace {

const std::string kTable =
    "| Day | Cost |\n| --- | ---: |\n| Mon | **120** |\n| [[o]] | |";
const std::string kNote = "top\n\n" + kTable + "\n\nend\n";
const Rows kDrawn = {"┌─────┬──────┐", "│ Day │ Cost │", "├─────┼──────┤",
                     "│ Mon │  120 │", "│ o   │      │", "└─────┴──────┘"};

// Rows of the note from one on.
Rows Some(const Bench& bench, std::size_t from, std::size_t count) {
  const auto all = bench.Screen();
  return {all.begin() + static_cast<std::ptrdiff_t>(from),
          all.begin() + static_cast<std::ptrdiff_t>(from + count)};
}

}  // namespace

TEST_CASE("tables: one stands for its lines until the cursor enters") {
  Bench bench(kNote);
  CHECK(Some(bench, 2, 6) == kDrawn);
  CHECK(bench.Screen()[9] == "end");
  bench.Press(Event::ArrowDown, 2);
  CHECK(Some(bench, 2, 2) == Rows{"| Day | Cost |", "| --- | ---: |"});
  CHECK(Some(bench, 6, 4) == Rows(kDrawn.begin(), kDrawn.end() - 2));
  Type(bench.tui, "X");
  bench.Press(Event::CtrlZ);
  CHECK(bench.Saved() == kNote);
  bench.Press(Event::ArrowUp);
  CHECK(Some(bench, 2, 6) == kDrawn);
}

TEST_CASE("tables: what is typed changes the drawing at once") {
  Bench bench(kNote);
  Click(bench, "Mon");
  Type(bench.tui, "Sun");
  CHECK(Says(bench, "│ SunMon │  120 │"));
  CHECK(bench.Saved().find("| SunMon | **120** |") != std::string::npos);
}

TEST_CASE("tables: a click goes to the text of its cell") {
  Bench bench(kNote);
  // Marks go before the text.
  Click(bench, "120");
  Type(bench.tui, "X");
  CHECK(bench.Saved().find("| X**120** |") != std::string::npos);
  bench.Press(Event::CtrlZ).Press(kCtrlEnd);
  auto empty = Where(bench, "│ o ");
  empty.x += 9;
  Click(bench, empty);
  Type(bench.tui, "7");
  CHECK(bench.Saved().find("| [[o]] | 7|") != std::string::npos);
}

TEST_CASE("tables: a link in a cell is followed with Ctrl") {
  Bench bench(kNote);
  Write(bench, "o.md", "the other\n");
  auto link = Where(bench, "│ o ");
  link.x += 2;
  Click(bench, link, /*control=*/true);
  CHECK(bench.Screen()[0] == "the other");
}

TEST_CASE("tables: a selection takes it whole") {
  Bench bench(kNote);
  DragTo(bench, Where(bench, "top"), Where(bench, "end"));
  bench.Press(Event::Backspace);
  CHECK(bench.Saved().find("Day") == std::string::npos);
}

TEST_CASE("tables: long cells wrap, with lines between rows") {
  Bench bench(
      "| Day | Where |\n|---|---|\n| Mon | one two three four five |\n"
      "| Tue | x |\n\n");
  bench.Press(kCtrlEnd);
  CHECK(Some(bench, 0, 8) ==
        Rows{"┌─────┬──────────────────┐", "│ Day │ Where            │",
             "├─────┼──────────────────┤", "│ Mon │ one two three    │",
             "│     │ four five        │", "├─────┼──────────────────┤",
             "│ Tue │ x                │", "└─────┴──────────────────┘"});
}

TEST_CASE("tables: one that does not fit is cut, and z shows it whole") {
  Bench bench(
      "| first column | second column | third column |\n|---|---|---|\n"
      "| extraordinary | extraordinary | the end |\n\n");
  bench.Press(kCtrlEnd);
  CHECK(bench.Screen()[0].starts_with("Wider than this window"));
  CHECK_FALSE(Says(bench, "the end"));
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "z");
  CHECK(Says(bench, "Table 1 of 1"));
  bench.Press(Event::ArrowRight, 20);
  CHECK(Says(bench, "the end"));
  bench.Press(Event::Escape);
  // The formatted view says so too, and a click opens it.
  bench.Press(Event::Character('p'));
  CHECK(Says(bench, "Wider than this window"));
  Click(bench, "first");
  CHECK(Says(bench, "Table 1 of 1"));
}

TEST_CASE("tables: the formatted view draws them alike") {
  Bench bench(kNote);
  Write(bench, "o.md", "the other\n");
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "p");
  for (const auto& row : kDrawn) CHECK(Says(bench, row));
  auto link = Where(bench, "│ o ");
  link.x += 2;
  Click(bench, link);
  CHECK(Says(bench, "the other"));
}

TEST_CASE("tables: a small one is not a reason for z") {
  Bench bench(kNote);
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "z");
  CHECK(Says(bench, "no diagrams"));
}

TEST_CASE("tables: writing in a long one is fast") {
  std::string body = "| a | b | c | d |\n|---|---|---|---|\n";
  for (int i = 0; i < 200; ++i) {
    body += "| some words | " + std::to_string(i) + " | **bold** | more |\n";
  }
  Bench bench(body);
  const auto start = std::chrono::steady_clock::now();
  for (int i = 0; i < 20; ++i) {
    Type(bench.tui, "x");
    bench.Frame();
  }
  const std::chrono::duration<double, std::milli> spent =
      std::chrono::steady_clock::now() - start;
  // Far more than it takes, as this runs beside other tests.
  CHECK(spent.count() / 20 < 100);
}

}  // namespace mandua::testing
