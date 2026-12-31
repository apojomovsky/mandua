#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/format.h"
#include "mandua/markdown.h"

namespace mandua {

/** @brief The state of the form that creates and edits a table.
 *
 * The apps draw it and tell what was pressed. Row 0 has the names of the
 * columns.
 */
class TableForm {
 public:
  /** @brief Most columns that a table can have. */
  static constexpr std::size_t kMostColumns = 128;

  /** @brief A place in the grid. */
  struct Spot {
    /** @brief Row, from the names. */
    std::size_t row = 0;
    /** @brief Column, from the left. */
    std::size_t column = 0;

    /** @brief Compares two places.
     * @param other Place to compare with.
     * @return True if they are the same.
     */
    bool operator==(const Spot& other) const = default;
  };

  /** @brief Where a table went in the note. */
  enum class Place : std::uint8_t {
    /** @brief Where it was, or where a new one was wanted. */
    kThere,
    /** @brief Below the one it was, which something else changed. */
    kBelow,
    /** @brief At the end, as the one it was is gone. */
    kAtEnd,
  };

  /** @brief What saving does to the note. */
  struct Saved {
    /** @brief The change, and where the cursor goes. */
    markdown::TextEdit edit;
    /** @brief Where the table went. */
    Place place = Place::kThere;
  };

  /** @brief Begins a new table, of three columns and a row. */
  TableForm();

  /** @brief Opens the table at a place of a note.
   * @param source Note contents.
   * @param at Place in it.
   * @return The form at that cell; nothing if there is no table that is drawn.
   */
  [[nodiscard]] static std::optional<TableForm> Open(std::string_view source,
                                                     std::size_t at);

  /** @brief Tells whether it began empty. @return False if it was opened. */
  [[nodiscard]] bool IsNew() const { return text_.empty(); }

  /** @brief Counts the columns. @return At least one. */
  [[nodiscard]] std::size_t Columns() const { return now_.columns.size(); }

  /** @brief Counts the rows. @return Those with the names included. */
  [[nodiscard]] std::size_t Rows() const { return now_.rows.size(); }

  /** @brief Gets the Markdown of a cell.
   * @param spot Place in the grid.
   * @return Its text, with bars as they are read.
   */
  [[nodiscard]] const std::string& Cell(Spot spot) const {
    return now_.rows.at(spot.row).cells.at(spot.column);
  }

  /** @brief Gets the side of a column.
   * @param column Its number.
   * @return Where its text goes.
   */
  [[nodiscard]] markdown::Side SideOf(std::size_t column) const {
    return now_.columns.at(column).side;
  }

  /** @brief Gets what a column is called.
   * @param column Its number.
   * @return Its name, or its number if it has none.
   */
  [[nodiscard]] std::string NameOf(std::size_t column) const;

  /** @brief Gets what a cell is called, for who does not see the grid.
   * @param spot Place in the grid.
   * @return The column and the row.
   */
  [[nodiscard]] std::string NameOf(Spot spot) const;

  /** @brief Tells how large the table is. @return Text to show. */
  [[nodiscard]] std::string Size() const;

  /** @brief Tells whether some rows had text that the note does not show.
   * @return If so, it is in new columns.
   */
  [[nodiscard]] bool HadMore() const { return had_more_; }

  /** @brief Gets the current cell. @return Place in the grid. */
  [[nodiscard]] Spot Current() const { return now_.at; }

  /** @brief Goes to a cell.
   * @param spot Place in the grid; the nearest one if it is outside.
   */
  void GoTo(Spot spot);

  /** @brief Goes to the next cell, in a new row after the last one. */
  void Next();

  /** @brief Goes to the cell before, if there is one. */
  void Back();

  /** @brief Goes to the cell below, in a new row if the last one has something.
   * @return False if it stayed, as there is nothing else to write.
   */
  bool Below();

  /** @brief Changes the current cell. Typing in one is undone at once.
   * @param text Its Markdown; line breaks become spaces.
   */
  void Write(std::string_view text);

  /** @brief Adds a row and goes to it.
   * @param above Whether it goes above the current one; never above the names.
   */
  void AddRow(bool above = false);

  /** @brief Moves the current row. The names stay on top.
   * @param by Rows down, or up if negative.
   */
  void MoveRow(int by);

  /** @brief Deletes the current row, unless it has the names. */
  void DeleteRow();

  /** @brief Adds a column and goes to it, unless there are too many.
   * @param left Whether it goes to the left of the current one.
   */
  void AddColumn(bool left = false);

  /** @brief Moves the current column.
   * @param by Columns to the right, or to the left if negative.
   */
  void MoveColumn(int by);

  /** @brief Deletes the current column, unless it is the last one. */
  void DeleteColumn();

  /** @brief Changes the side of the current column.
   * @param side Where its text goes.
   */
  void SetSide(markdown::Side side);

  /** @brief Does what a letter after `Ctrl+T` asks for.
   * @param key `R` or `C` to add a row or a column, `D` or `X` to delete them,
   * and `A` for the next side.
   * @return False for any other.
   */
  bool Letter(char key);

  /** @brief Gets how a cell looks.
   * @param spot Place in the grid.
   * @return Its text, formatted.
   */
  [[nodiscard]] std::vector<markdown::Span> Looks(Spot spot) const;

  /** @brief Undoes the last change. @return False if there is none. */
  bool Undo();

  /** @brief Does again what was undone. @return False if there is none. */
  bool Redo();

  /** @brief Tells whether saving would change something.
   * @return False if it is as it was opened, or a new one is empty.
   */
  [[nodiscard]] bool Changed() const;

  /** @brief Writes the table in a note.
   * @param source What the note says now, which may have changed meanwhile.
   * @param cursor Place of the cursor in it. A new table goes below, and it
   * stays where it is if it was not in the table that changes.
   * @return The change to make; nothing if there is none.
   */
  [[nodiscard]] std::optional<Saved> Save(std::string_view source,
                                          std::size_t cursor) const;

  /** @brief Tells where a table went, if not where it was wanted.
   * @param place Where it is.
   * @return Text to show; empty if there is nothing to say.
   */
  [[nodiscard]] static std::string Notice(Place place);

  /** @brief Writes the table for a note of its own. @return Its Markdown. */
  [[nodiscard]] std::string Alone() const;

 private:
  struct Column {
    markdown::Side side = markdown::Side::kLeft;
    // Whether a column to the left says so.
    bool colon = false;
    // Which one it was; none if it is new.
    std::optional<std::size_t> from = {};
    bool operator==(const Column&) const = default;
  };
  struct Row {
    std::vector<std::string> cells;
    // Which one it was; none if it is new.
    std::optional<std::size_t> from = {};
    // Whether it is written only if it has something.
    bool spare = false;
    bool operator==(const Row&) const = default;
  };
  struct State {
    std::vector<Column> columns;
    std::vector<Row> rows;
    Spot at;
  };
  struct Written {
    std::string text;
    // Where the current cell begins.
    std::size_t at = 0;
  };

  void Remember();
  [[nodiscard]] bool Empty(const Row& row) const;
  [[nodiscard]] std::vector<const Row*> Kept(const State& state) const;
  [[nodiscard]] std::string LineOf(const Row& row,
                                   const std::vector<std::size_t>& widths,
                                   std::size_t* at) const;
  [[nodiscard]] std::string DashesOf(
      const std::vector<Column>& columns,
      const std::vector<std::size_t>& widths) const;
  // Aligned, with something before the first line and before the others.
  [[nodiscard]] Written Align(const State& state, const std::string& first,
                              const std::string& others,
                              const std::string& end) const;
  // With the lines that did not change as they were.
  [[nodiscard]] Written Rewrite() const;

  State now_;
  State before_;
  std::vector<State> undo_;
  std::vector<State> redo_;
  // The cell where the last change was typed.
  std::optional<Spot> typing_;
  bool had_more_ = false;

  // As it was opened: its text, how many equal ones there are before it, which
  // table of the note it is, and of how many.
  std::string text_;
  std::size_t equal_before_ = 0;
  std::size_t number_ = 0;
  std::size_t tables_ = 0;
  std::vector<std::string> lines_;
  std::string first_;
  std::string others_;
  std::string end_ = "\n";
  // How wide its columns are, if they are aligned.
  std::vector<std::size_t> widths_;
};

}  // namespace mandua
