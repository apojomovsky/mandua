#pragma once

#include <wx/dialog.h>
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
   * @param in_title_bar Whether it takes the place of the title bar of the
   * desktop; only before the window is first shown.
   */
  TopRow(wxFrame* frame, std::vector<Button> buttons, bool in_title_bar);

  /** @brief Tells whether the row can be the title bar.
   * @return False if the system or its user leave that to the desktop.
   */
  [[nodiscard]] static bool FitsTitleBar();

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

/** @brief Gives a dialog a title bar like the one of its window, if that has
 * its own.
 * @param dialog Dialog that was just created, with a title and a parent.
 */
void MatchTitleBar(wxDialog* dialog);

}  // namespace mandua::gui
