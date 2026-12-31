#pragma once

#include <wx/button.h>
#include <wx/checkbox.h>

#include <optional>

#include "desktop/popup.h"

namespace mandua::gui {

/** @brief A question with two buttons that say what they do.
 *
 * `Enter` presses the one with the keyboard, which `Tab` and the arrows move,
 * and `Esc` is for not going on.
 */
class Question : public Popup {
 public:
  /** @brief What it says. */
  struct Words {
    /** @brief What is asked. */
    wxString question;
    /** @brief What there is to know before; may be empty. */
    wxString details;
    /** @brief Name of the button that goes on. */
    wxString yes;
    /** @brief Name of the button that does not. */
    wxString no;
    /** @brief Name of a button to leave everything as it is, if any. */
    wxString back = {};
    /** @brief What can be marked as well, if anything. */
    wxString also = {};
  };

  /** @brief Creates a question, not shown yet.
   * @param parent Window it is about.
   * @param title Name for the desktop.
   * @param words What it says.
   * @param harmless Whether the keyboard starts at the button that goes on.
   */
  Question(wxWindow* parent, const wxString& title, const Words& words,
           bool harmless = false);

  /** @brief Asks and waits.
   * @return Whether to go on.
   */
  bool Ask();

  /** @brief Asks where both buttons do something.
   * @return True for the one that goes on, false for the other, and nothing if
   * it was closed.
   */
  std::optional<bool> Choose();

  /** @brief Tells whether what can be marked is.
   * @return False too if there is nothing to mark.
   */
  [[nodiscard]] bool Also() const;

 private:
  void HandleKey(wxKeyEvent& event);

  wxButton* yes_;
  wxButton* no_;
  wxButton* back_ = nullptr;
  wxCheckBox* also_ = nullptr;
};

}  // namespace mandua::gui
