#pragma once

#include <wx/html/winpars.h>

#include <cstddef>
#include <utility>
#include <vector>

#include "mandua/settings.h"

namespace mandua::gui {

/** @brief How high the rows of a note are, whatever is in them. */
struct Row {
  /** @brief Pixels above the line that letters stand on. */
  int ascent = 0;
  /** @brief Pixels below it. */
  int descent = 0;

  /** @brief Gets the whole height.
   * @return Pixels from one row to the next.
   */
  [[nodiscard]] int Height() const { return ascent + descent; }
};

/** @brief Works out the rows of the editor with live preview.
 * @param window Window they are for.
 * @param settings Preferences holding the fonts.
 * @return Room for the largest heading, which all rows have.
 */
Row RowOf(wxWindow* window, const Settings& settings);

/** @brief Reads the HTML of a note into a page that looks like the editor.
 *
 * The rows are as high, there is one between blocks, links are not underlined,
 * and the marks of lists, tasks and rules are the same.
 */
class PageParser : public wxHtmlWinParser {
 public:
  /** @brief Creates a parser.
   * @param window Viewer that shows the page.
   */
  explicit PageParser(wxHtmlWindow* window);

  /** @brief Sets the rows of the next page.
   * @param row Their height.
   */
  void SetRow(const Row& row) { row_ = row; }

  /** @brief Gets the rows of the page.
   * @return Their height.
   */
  [[nodiscard]] const Row& GetRow() const { return row_; }

  /** @brief A byte of the note and the cell that shows it. */
  using Place = std::pair<std::size_t, const wxHtmlCell*>;

  /** @brief Gets where parts of the note are in the last page.
   * @return Places in the order of the note.
   */
  [[nodiscard]] const std::vector<Place>& Places() const { return places_; }

  /** @brief Remembers a place of the page being read.
   * @param place Byte and cell.
   */
  void AddPlace(const Place& place) { places_.push_back(place); }

  /** @cond */
  void InitParser(const wxString& source) override;
  /** @endcond */

 protected:
  /** @cond */
  void AddText(const wxString& text) override;
  /** @endcond */

 private:
  Row row_;
  std::vector<Place> places_;
};

}  // namespace mandua::gui
