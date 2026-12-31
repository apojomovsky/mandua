#pragma once

#include <wx/button.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <functional>
#include <vector>

#include "desktop/editor.h"
#include "desktop/icons.h"

namespace mandua::gui {

/** @brief The row below the note that finds a text in it, and replaces it. */
class FindBar : public wxPanel {
 public:
  /** @brief What it asks for. */
  struct Handlers {
    /** @brief Another text is wanted, or the match before or after. */
    std::function<void(bool forward, bool typed)> find;
    /** @brief The selected match has to change, or all of them. */
    std::function<void(bool all)> replace;
    /** @brief It was closed. */
    std::function<void()> close;
  };

  /** @brief Creates the row, hidden.
   * @param parent Owning window.
   * @param handlers What to call.
   */
  FindBar(wxWindow* parent, Handlers handlers);

  /** @brief Adopts the current theme and zoom. */
  void Restyle();

  /** @brief Shows it, with the keyboard in the text to find.
   * @param wanted Text to find; if empty, the last one.
   * @param replacing Whether to offer replacing too.
   */
  void Open(const wxString& wanted, bool replacing);

  /** @brief Tells which match is selected.
   * @param place The match; none if there are no matches.
   */
  void Tell(const Editor::Place& place);

  /** @brief Does what a key asks for, if it has the keyboard.
   * @param event The key.
   * @return Whether the key was for it.
   */
  bool HandleKey(const wxKeyEvent& event);

  /** @brief Gets the text to find.
   * @return As written.
   */
  [[nodiscard]] wxString Wanted() const { return wanted_->GetValue(); }

  /** @brief Gets the text to put in its place.
   * @return As written.
   */
  [[nodiscard]] wxString Replacement() const { return with_->GetValue(); }

 private:
  void ShowReplacing(bool on);

  Handlers handlers_;
  wxTextCtrl* wanted_;
  wxTextCtrl* with_;
  wxStaticText* count_;
  wxButton* one_;
  wxButton* all_;
  std::vector<IconButton*> tools_;
  wxSizer* second_;
};

}  // namespace mandua::gui
