#include "terminal/table_text.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include <ftxui/screen/string.hpp>

#include "mandua/table.h"

#include "terminal/preview.h"

namespace mandua {
namespace {

// Longer words are cut before the table takes more than its room.
constexpr double kWord = 12;

int WidthOf(std::string_view text) {
  return ftxui::string_width(PrintableLine(std::string(text)));
}

// A line across the table, with what goes at its ends and where others meet it.
TableText::Line Rule(const std::vector<int>& across, std::size_t row,
                     const char* left, const char* meet, const char* right) {
  std::string text = left;
  for (std::size_t i = 1; i < across.size(); ++i) {
    for (int x = across[i - 1] + 1; x < across[i]; ++x) text += "─";
    text += i + 1 < across.size() ? meet : right;
  }
  return {{{std::move(text)}}, row};
}

}  // namespace

TableText DrawTable(const markdown::Block& table, int columns) {
  const auto count = static_cast<int>(
      table.children.empty() ? 0 : table.children[0].children.size());
  markdown::TableRoom room;
  if (columns > 0) {
    // A blank at each side of a cell, and the lines.
    room = {.width = static_cast<double>(std::max(columns - 3 * count - 1, 1)),
            .word = kWord};
  }
  const auto layout = markdown::LayOutTable(
      table, room, [](std::string_view text, const markdown::Span&, bool) {
        return static_cast<double>(WidthOf(text));
      });
  TableText drawn;
  if (layout.columns.empty()) return drawn;
  drawn.across.push_back(0);
  for (const double column : layout.columns) {
    drawn.across.push_back(drawn.across.back() + static_cast<int>(column) + 3);
  }
  const auto& across = drawn.across;
  drawn.columns = across.back() + 1;
  drawn.lines.push_back(Rule(across, 0, "┌", "┬", "┐"));
  const bool tall = std::any_of(layout.rows.begin(), layout.rows.end(),
                                [](const markdown::TableRow& row) {
                                  return row.lines > 1;
                                });
  for (std::size_t r = 0; r < layout.rows.size(); ++r) {
    const auto& row = layout.rows[r];
    if (r > 0 && (tall || layout.rows[r - 1].header)) {
      drawn.lines.push_back(Rule(across, r - 1, "├", "┼", "┤"));
    }
    for (std::size_t i = 0; i < row.lines; ++i) {
      TableText::Line line{{}, r};
      int x = 0;
      const auto fill = [&](int to) {
        std::string blank;
        for (; x < to; ++x) {
          blank +=
              std::binary_search(across.begin(), across.end(), x) ? "│" : " ";
        }
        if (!blank.empty()) line.runs.push_back({std::move(blank)});
      };
      // They are in the order of columns, and of the text in each.
      for (const auto& part : row.parts) {
        if (part.line != i) continue;
        fill(across[part.column] + 2 + static_cast<int>(part.x));
        line.runs.push_back({PrintableLine(part.text), part.look, row.header});
        x += WidthOf(part.text);
      }
      fill(drawn.columns);
      drawn.lines.push_back(std::move(line));
    }
  }
  drawn.lines.push_back(Rule(across, layout.rows.size() - 1, "└", "┴", "┘"));
  return drawn;
}

const markdown::Block* CellAt(const markdown::Block& table,
                              const TableText& text, std::size_t line, int x) {
  if (line >= text.lines.size() || text.across.empty()) return nullptr;
  const auto& cells = table.children[text.lines[line].row].children;
  if (cells.empty()) return nullptr;
  const auto after =
      std::upper_bound(text.across.begin() + 1, text.across.end() - 1, x);
  const auto column = static_cast<std::size_t>(after - text.across.begin()) - 1;
  return &cells[std::min(column, cells.size() - 1)];
}

}  // namespace mandua
