#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/markdown.h"
#include "mandua/text.h"

namespace mandua::markdown {

/** @brief Shares out the width of a table among its columns.
 *
 * Those that ask for less than the others get it all, so that what is short
 * stays on one line, and leave the rest to the long ones.
 *
 * @param least Width of the longest word of each column.
 * @param most Width of each column on a single line.
 * @param room What there is for all of them.
 * @return Width of each column; together no more than there is.
 */
[[nodiscard]] std::vector<double> ShareColumns(const std::vector<double>& least,
                                               const std::vector<double>& most,
                                               double room);

/** @brief Gets the width of some text of a table.
 *
 * It is given the text, how it is formatted, and whether it is in the header.
 */
using MeasureText =
    std::function<double(std::string_view text, const Span& look, bool header)>;

/** @brief Text of a cell that goes on one line with one look. */
struct TablePart {
  /** @brief Column of the cell, from 0. */
  std::size_t column = 0;
  /** @brief Line inside the row, from 0. */
  std::size_t line = 0;
  /** @brief Where it goes, from the left of the text of the column. */
  double x = 0;
  /** @brief What to write. */
  std::string text;
  /** @brief How; belongs to the table that was laid out. */
  const Span* look = nullptr;
};

/** @brief A row of a table that was laid out. */
struct TableRow {
  /** @brief Whether it is the header. */
  bool header = false;
  /** @brief How many lines its longest cell takes, at least 1. */
  std::size_t lines = 1;
  /** @brief Its text. */
  std::vector<TablePart> parts;
};

/** @brief Where everything in a table goes. */
struct TableLayout {
  /** @brief Width of the text of each column. */
  std::vector<double> columns;
  /** @brief Rows, from the top. */
  std::vector<TableRow> rows;
};

/** @brief How much room a table has. */
struct TableRoom {
  /** @brief Width for the text of all columns, or 0 for as much as they ask. */
  double width = 0;
  /** @brief Longest word that is kept whole even if the table then takes more
   * than its room, or 0 to never take more. */
  double word = 0;
};

/** @brief Lays out a table, wrapping its cells between words.
 * @param table Element of kind Kind::kTable; must outlive the result.
 * @param room How much room there is.
 * @param measure Measures text.
 * @return Where everything goes; without columns if the table has none.
 */
[[nodiscard]] TableLayout LayOutTable(const Block& table, const TableRoom& room,
                                      const MeasureText& measure);

/** @brief Finds where the first cell of the names of a table can begin, as
 * they may be on the line where an item of a list does.
 * @param line A line.
 * @param at Where it begins.
 * @return Place after blanks and marks of lists.
 */
[[nodiscard]] std::size_t SkipMarkers(std::string_view line, std::size_t at);

/** @brief Finds the cells of a row.
 * @param line Text up to the end of the row.
 * @param at Where the row begins in it.
 * @return Where each cell is, with its blanks and without the bars.
 */
[[nodiscard]] std::vector<mandua::Span> CellsIn(std::string_view line,
                                                std::size_t at);

/** @brief Finds the text of the cells of a table.
 * @param table Table as Parse() gives it; receives the places in the `begin` of
 * its cells, also of those that are empty.
 * @param source Lines of the table and nothing else; places are from its
 * beginning.
 */
void PlaceCells(Block& table, std::string_view source);

/** @brief Lists the tables of a note that are not quoted.
 * @param blocks Parsed note.
 * @return Tables, in order.
 */
[[nodiscard]] std::vector<const Block*> TablesIn(
    const std::vector<Block>& blocks);

}  // namespace mandua::markdown
