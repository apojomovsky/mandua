#pragma once

#include <wx/bitmap.h>
#include <wx/window.h>

#include <cstddef>
#include <optional>
#include <string>

#include "mandua/table.h"

namespace mandua::gui {

/** @brief What is at a point of a drawn table. */
struct TableSpot {
  /** @brief Byte of its source where the text of the cell begins. */
  std::size_t begin = 0;
  /** @brief The link that is there, if any. */
  std::optional<markdown::Link> link = {};
};

/** @brief Draws tables in the current theme, sharp on the screen of a window.
 */
class TableView {
 public:
  /** @brief Creates it for one kind of text.
   * @param window Window the tables are for; must outlive this.
   * @param font Font of the text, at the current zoom.
   */
  TableView(const wxWindow* window, const wxFont& font);

  /** @brief Draws a table.
   * @param table Element of kind markdown::Kind::kTable.
   * @param width Widest it can be, in pixels.
   * @return Picture, or an invalid one if it would be too large.
   */
  [[nodiscard]] wxBitmap Draw(const markdown::Block& table, int width) const;

  /** @brief Finds what was drawn at a point.
   * @param table Table as it was drawn.
   * @param width Widest it could be, in pixels.
   * @param point Point from its top left corner.
   * @return What is there, or the nearest cell.
   */
  [[nodiscard]] std::optional<TableSpot> At(const markdown::Block& table,
                                            int width,
                                            const wxPoint& point) const;

 private:
  struct Place;

  [[nodiscard]] Place Arrange(const markdown::Block& table, int width) const;
  [[nodiscard]] wxFont FontOf(const markdown::Span& look, bool header) const;

  const wxWindow* window_;
  wxFont font_;
  wxFont code_;
  int line_ = 0;
  // Around the text of a cell.
  int side_ = 0;
  int above_ = 0;
};

}  // namespace mandua::gui
