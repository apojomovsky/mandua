#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "mandua/markdown.h"

namespace mandua {

/** @brief Characters of a drawn table that look the same. */
struct TableRun {
  /** @brief What to write; safe for a terminal. */
  std::string text;
  /** @brief How, or null for lines and room; belongs to the table. */
  const markdown::Span* look = nullptr;
  /** @brief Whether it is text of the header. */
  bool header = false;
};

/** @brief A table drawn with characters. */
struct TableText {
  /** @brief A line of the screen. */
  struct Line {
    /** @brief What it says, from the left. */
    std::vector<TableRun> runs;
    /** @brief Row of the table it is of, or the one above a line. */
    std::size_t row = 0;
  };
  /** @brief Its lines, from the top. */
  std::vector<Line> lines;
  /** @brief Column of the screen of each line between cells. */
  std::vector<int> across;
  /** @brief How many columns of the screen it takes. */
  int columns = 0;
};

/** @brief Draws a table.
 * @param table Element of kind markdown::Kind::kTable; must outlive the result.
 * @param columns Columns of the screen that it should fit in, or 0 for as many
 * as it asks for. It takes more if words would have to be cut too short.
 * @return Its lines; none if the table has no columns.
 */
[[nodiscard]] TableText DrawTable(const markdown::Block& table, int columns);

/** @brief Finds the cell of a drawn table at a place.
 * @param table The table.
 * @param text What DrawTable() gave.
 * @param line Line of the drawing.
 * @param x Column of the drawing.
 * @return The nearest cell, or null if there is none.
 */
[[nodiscard]] const markdown::Block* CellAt(const markdown::Block& table,
                                            const TableText& text,
                                            std::size_t line, int x);

}  // namespace mandua
