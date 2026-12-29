#pragma once

#include <wx/dialog.h>

namespace mandua::gui {

/** @brief Something that one opens for a moment, without a title bar.
 *
 * It takes the keyboard, and closes when the window behind it is clicked, as
 * with `Esc`. Dialogs that may hold what took long to type are no pop-ups.
 */
class Popup : public wxDialog {
 public:
  /** @brief Creates a pop-up, not shown yet.
   * @param parent Window behind it.
   * @param title Name for the desktop and for screen readers.
   */
  Popup(wxWindow* parent, const wxString& title);

  /** @brief Stops watching the window behind. */
  ~Popup() override;

  Popup(const Popup&) = delete;
  Popup& operator=(const Popup&) = delete;
};

/** @brief Tells that a pop-up menu is open, for as long as it exists. */
class MenuOpen {
 public:
  MenuOpen();
  ~MenuOpen();
  MenuOpen(const MenuOpen&) = delete;
  MenuOpen& operator=(const MenuOpen&) = delete;

  /** @brief Tells whether somebody is answering a dialog or a pop-up menu.
   *
   * What they were opened for has to stay until then.
   * @return True if one of them is open.
   */
  [[nodiscard]] static bool Answering();
};

}  // namespace mandua::gui
