#pragma once

#include <wx/frame.h>

#include <functional>
#include <memory>
#include <vector>

#include "desktop/icons.h"

namespace mandua::gui {

/** @brief The row over everything: the logo, the menus, the name of the note
 * and a few buttons.
 *
 * It takes the menu bar of the window in, which otherwise works as ever. Only
 * GTK can do that; elsewhere the menu bar stays as it is, and what the buttons
 * do is in the menus.
 */
class TopRow {
 public:
  /** @brief A button at the end of the row. */
  struct Button {
    /** @brief Drawing. */
    Icon icon;
    /** @brief Tooltip. */
    wxString hint;
    /** @brief Called on click. */
    std::function<void()> run;
  };

  /** @brief Creates the row.
   * @param frame Window, which already has its menus; must outlive the row.
   * @param buttons Its buttons, from left to right.
   */
  TopRow(wxFrame* frame, std::vector<Button> buttons);

  ~TopRow();

  TopRow(const TopRow&) = delete;
  TopRow& operator=(const TopRow&) = delete;

  /** @brief Shows the name of the note.
   * @param name Name, or nothing.
   */
  void SetName(const wxString& name);

  /** @brief Shows what a button opens as open or not.
   * @param index Which one, from the left.
   * @param on Whether it is open.
   */
  void SetOn(std::size_t index, bool on);

  /** @brief Adopts the current theme and zoom. */
  void Restyle();

 private:
  struct Parts;
  std::unique_ptr<Parts> parts_;
};

}  // namespace mandua::gui
