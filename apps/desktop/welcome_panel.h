#pragma once

#include <wx/button.h>
#include <wx/panel.h>

#include <functional>
#include <vector>

class wxBoxSizer;    // NOLINT(readability-identifier-naming)
class wxStaticText;  // NOLINT(readability-identifier-naming)

namespace mandua::gui {

/** @brief What a new folder begins with: where notes are, and what to do.
 *
 * None of it has to be chosen, as notes and tasks can be written at once.
 */
class WelcomePanel : public wxPanel {
 public:
  /** @brief Reactions of the window. */
  struct Handlers {
    /** @brief The notes stay on this computer. */
    std::function<void()> start;
    /** @brief They are to be on other devices too. */
    std::function<void()> devices;
    /** @brief There is a folder with notes to use. */
    std::function<void()> folder;
  };

  /** @brief Creates it.
   * @param parent Owning window.
   * @param handlers Reactions; all must be set.
   */
  WelcomePanel(wxWindow* parent, Handlers handlers);

  /** @brief Gives the keyboard to its first button. */
  void Focus() { start_->SetFocus(); }

  /** @brief Adopts the current theme and zoom, and breaks the lines again.
   * @param width Room there is, in pixels.
   * @return Height that it needs.
   */
  int Fit(int width);

 private:
  void Paint();

  wxStaticText* title_;
  wxStaticText* body_;
  wxStaticText* choice_;
  wxStaticText* about_;
  wxWindow* picture_;
  wxButton* start_;
  wxButton* devices_;
  std::vector<wxButton*> links_;
  wxBoxSizer* column_;
};

}  // namespace mandua::gui
