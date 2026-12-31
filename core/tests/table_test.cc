#include "mandua/table.h"

#include <algorithm>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/live_view.h"

namespace {

using mandua::markdown::Block;
using mandua::markdown::Inset;
using mandua::markdown::LayOutTable;
using mandua::markdown::Parse;
using mandua::markdown::ShareColumns;
using mandua::markdown::Span;
using mandua::markdown::TableLayout;
using mandua::markdown::TablesIn;
using mandua::markdown::ViewLive;
using Widths = std::vector<double>;

// Every letter is one wide.
double Letters(std::string_view text, const Span&, bool) {
  return static_cast<double>(
      std::count_if(text.begin(), text.end(), [](char c) {
        return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
      }));
}

Block TableOf(const std::string& note) {
  const auto blocks = Parse(note);
  const auto tables = TablesIn(blocks);
  REQUIRE(tables.size() == 1);
  return *tables[0];
}

// Lines of a row, with `|` between columns.
std::vector<std::string> Lines(const TableLayout& layout, std::size_t row) {
  std::vector<std::string> lines;
  for (std::size_t i = 0; i < layout.rows[row].lines; ++i) {
    std::string line;
    for (std::size_t c = 0; c < layout.columns.size(); ++c) {
      std::string cell(static_cast<std::size_t>(layout.columns[c]), ' ');
      for (const auto& part : layout.rows[row].parts) {
        if (part.column == c && part.line == i) {
          cell.replace(static_cast<std::size_t>(part.x), part.text.size(),
                       part.text);
        }
      }
      line += (c == 0 ? "" : "|") + cell;
    }
    lines.push_back(line);
  }
  return lines;
}

// Text that each cell begins with, in its source.
std::vector<std::string> Places(const std::string& note) {
  const auto view = ViewLive(note);
  REQUIRE(view.insets.size() == 1);
  const Inset& inset = view.insets[0];
  CHECK(inset.kind == Inset::Kind::kTable);
  CHECK(inset.source == note.substr(inset.begin, inset.end - inset.begin));
  std::vector<std::string> places;
  for (const Block& row : inset.table->children) {
    for (const Block& cell : row.children) {
      REQUIRE(cell.begin.has_value());
      REQUIRE(*cell.begin <= inset.source.size());
      places.push_back(inset.source.substr(*cell.begin, 3));
    }
  }
  return places;
}

}  // namespace

TEST_CASE("columns that ask for little get it all") {
  CHECK(ShareColumns({2, 5}, {4, 20}, 30) == Widths{4, 20});
  CHECK(ShareColumns({2, 5}, {4, 40}, 24) == Widths{4, 20});
  CHECK(ShareColumns({2, 5, 5}, {4, 40, 40}, 24) == Widths{4, 10, 10});
  // Not even the longest words fit.
  CHECK(ShareColumns({2, 50, 50}, {4, 60, 60}, 22) == Widths{2, 10, 10});
  CHECK(ShareColumns({}, {}, 10).empty());
}

TEST_CASE("cells wrap between words and go to their side") {
  const auto table = TableOf(
      "| Day | Where | Cost |\n| --- | :-: | ---: |\n"
      "| Mon | The old harbour | 120 |\n| Tue | Sea |\n");
  auto layout = LayOutTable(table, {}, Letters);
  CHECK(layout.columns == Widths{3, 15, 4});
  CHECK(layout.rows[0].header);
  CHECK_FALSE(layout.rows[1].header);
  CHECK(Lines(layout, 0) ==
        std::vector<std::string>{"Day|     Where     |Cost"});
  CHECK(Lines(layout, 2) ==
        std::vector<std::string>{"Tue|      Sea      |    "});
  layout = LayOutTable(table, {.width = 15}, Letters);
  CHECK(layout.columns == Widths{3, 8, 4});
  CHECK(Lines(layout, 1) ==
        std::vector<std::string>{"Mon|The old | 120", "   |harbour |    "});
}

TEST_CASE("a word longer than its column is cut only if it has to be") {
  const auto table = TableOf("a | b\n-|-\nñandúes | incomprehensible\n");
  // Nothing takes more than there is.
  auto layout = LayOutTable(table, {.width = 10}, Letters);
  CHECK(layout.columns == Widths{5, 5});
  CHECK(layout.rows[1].lines == 4);
  // The table takes more, but no word of up to so many letters is cut.
  layout = LayOutTable(table, {.width = 10, .word = 12}, Letters);
  CHECK(layout.columns == Widths{7, 12});
  CHECK(layout.rows[1].lines == 2);
}

TEST_CASE("cells keep the look of their text") {
  const auto table =
      TableOf("| a |\n|---|\n| so**me** [[Plan]] `x` ~~no~~ |\n");
  const auto layout = LayOutTable(table, {}, Letters);
  CHECK(Lines(layout, 1) == std::vector<std::string>{"some Plan x no"});
  const auto& parts = layout.rows[1].parts;
  CHECK(parts[1].text == "me");
  CHECK(parts[1].look->bold);
  CHECK(std::any_of(parts.begin(), parts.end(), [](const auto& part) {
    return part.text == "Plan" && part.look->link == "Plan";
  }));
  // A word that changes its look inside is still one word.
  CHECK(LayOutTable(table, {.width = 4}, Letters).rows[1].lines == 3);
}

TEST_CASE("tables are found while writing, with the place of each cell") {
  using List = std::vector<std::string>;
  CHECK(Places("x\n\n| Day | Cost |\n| --- | ---: |\n| **M** | 12 |\n\ny") ==
        List{"Day", "Cos", "**M", "12 "});
  CHECK(Places("a|b\n-|-\n1|2") == List{"a|b", "b\n-", "1|2", "2"});
  CHECK(Places("| a | b |\r\n|---|---|\r\n| c | d |\r\n") ==
        List{"a |", "b |", "c |", "d |"});
  CHECK(Places("- [ ] x\n- | a | b |\n  |---|---|\n  | c | d |\n") ==
        List{"a |", "b |", "c |", "d |"});
  // Empty, missing and with a bar that is text.
  CHECK(Places("| a | b |\n|---|---|\n|   | x \\| y |\n| z\n") ==
        List{"a |", "b |", " | ", "x \\", "z", ""});
  // The first text is not in the header.
  CHECK(Places("|   |   |\n|---|---|\n| c | d |\n") ==
        List{" | ", " |\n", "c |", "d |"});
}

TEST_CASE("cells are read as they are written") {
  using List = std::vector<std::string>;
  const auto texts = [](const std::string& row) {
    List found;
    const Block table = TableOf("| a | b | c |\n|---|---|---|\n" + row + "\n");
    for (const Block& cell : table.children.at(1).children) {
      std::string& text = found.emplace_back();
      for (const Span& span : cell.spans) text += span.text;
    }
    return found;
  };
  // Two bars together have an empty cell between them.
  CHECK(texts("| x || z |") == List{"x", "", "z"});
  CHECK(texts("|| y | z |") == List{"", "y", "z"});
  CHECK(texts("| x |||") == List{"x", "", ""});
  CHECK(Places("| a | b | c |\n|---|---|---|\n| x || z |\n") ==
        List{"a |", "b |", "c |", "x |", "| z", "z |"});
  CHECK(texts("  x || z") == List{"x", "", "z"});
  CHECK(texts("| `x || y` | z |") == List{"x || y", "z", ""});
  CHECK(texts("| x || y | z |") == List{"x", "", "y"});
  // The backslash is only for the table.
  CHECK(texts("| `x \\| y` | b | c |") == List{"x | y", "b", "c"});
  CHECK(texts("| [[Ana\\|she]] | b | c |") == List{"she", "b", "c"});
  const Block table = TableOf("| a |\n|---|\n| [[Ana\\|she]] |\n");
  CHECK(table.children.at(1).children.at(0).spans.at(0).link ==
        TableOf("| a |\n|---|\n| [[Ana]] |\n")
            .children.at(1)
            .children.at(0)
            .spans.at(0)
            .link);
}

TEST_CASE("what is not a table to draw stays as text") {
  CHECK(ViewLive("| a | b |\n").insets.empty());
  CHECK(ViewLive("> | a | b |\n> |---|---|\n> | c | d |\n").insets.empty());
  CHECK(ViewLive("```\n| a |\n|---|\n```\n").insets.empty());
  CHECK(ViewLive("|  |\n|--|\n|  |\n").insets.empty());
}

TEST_CASE("several tables keep their own text") {
  const std::string note =
      "|a|\n|-|\n\n> |q|\n> |-|\n\n|b|\n|-|\n|c|\n\n```mermaid\nx\n```\n";
  const auto view = ViewLive(note);
  REQUIRE(view.insets.size() == 3);
  CHECK(view.insets[0].source == "|a|\n|-|");
  CHECK(view.insets[1].source == "|b|\n|-|\n|c|");
  CHECK(view.insets[1].table->children[1].children[0].spans[0].text == "c");
  CHECK(view.insets[2].table == nullptr);
}
