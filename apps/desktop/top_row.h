#pragma once

#include <wx/dialog.h>
#include <wx/frame.h>

#include <functional>
#include <memory>
#include <vector>

#include "desktop/icons.h"

namespace mandua::gui {

/** @brief The row over everything: the logo, the menus, the places of the app
 * and a few buttons.
 *
 * It takes the menu bar of the window in, which otherwise works as ever. On
 * Windows that is only so when it is the title bar; otherwise the menu bar
 * stays as it is, with the places below it, and what the buttons do is in the
 * menus.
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

  /** @brief One of the places of the app, in the middle of the row. */
  struct Place {
    /** @brief Drawing. */
    Icon icon;
    /** @brief Its name. */
    wxString name;
    /** @brief Tooltip. */
    wxString hint;
    /** @brief Called on click. */
    std::function<void()> run;
  };

  /** @brief Creates the row.
   * @param frame Window, which already has its menus; must outlive the row.
   * @param places Its places, from left to right.
   * @param buttons Its buttons, from left to right.
   * @param in_title_bar Whether it takes the place of the title bar of the
   * desktop; only before the window is first shown.
   */
  TopRow(wxFrame* frame, std::vector<Place> places, std::vector<Button> buttons,
         bool in_title_bar);

  /** @brief Gets the row, where it is not in the menu bar.
   * @return A child of the window to lay out over the rest, or `nullptr`.
   */
  [[nodiscard]] wxWindow* Window() const;

  /** @brief Tells whether the row can be the title bar.
   * @return False if the system or its user leave that to the desktop.
   */
  [[nodiscard]] static bool FitsTitleBar();

  ~TopRow();

  TopRow(const TopRow&) = delete;
  TopRow& operator=(const TopRow&) = delete;

  /** @brief Shows which place is open.
   * @param index Which one, from the left.
   */
  void SetPlace(std::size_t index);

  /** @brief Shows a number after the name of a place.
   * @param index Which one, from the left.
   * @param count The number; none if 0.
   */
  void SetCount(std::size_t index, std::size_t count);

  /** @brief Shows the buttons, or not where they have no use.
   * @param show Whether to show them.
   */
  void ShowButtons(bool show);

  /** @brief Leaves out the names of the places if there is no room. */
  void Fit();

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

/** @brief Gives a dialog the size of its contents, whatever its title bar and
 * its shadow take.
 *
 * Also when it is open and its contents have changed.
 * @param dialog Dialog with a sizer.
 */
void FitDialog(wxDialog* dialog);

}  // namespace mandua::gui
