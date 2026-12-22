#pragma once

#include <wx/dialog.h>
#include <wx/textctrl.h>

#include <functional>
#include <optional>
#include <vector>

#include "gui/note_list.h"

namespace mandua::gui {

/** @brief Keyboard-first overlay: a query box above matching rows. */
class Palette : public wxDialog {
 public:
  /** @brief Produces the rows for a query. */
  using Provider = std::function<std::vector<ListItem>(const wxString&)>;

  /** @brief Creates the overlay near the top of its parent.
   * @param parent Window to cover.
   * @param hint Placeholder of the query box.
   * @param provider Called on every query change.
   * @param initial Text already in the query box, selected.
   */
  Palette(wxWindow* parent, const wxString& hint, Provider provider,
          const wxString& initial = "");

  /** @brief Puts the cursor after the initial text so typing extends it. */
  void ContinueTyping() { query_->SetInsertionPointEnd(); }

  /** @brief Shows the overlay until a row is chosen or it is dismissed.
   * @return The chosen row, or an empty optional.
   */
  std::optional<ListItem> Choose();

 private:
  void RefreshRows();

  wxTextCtrl* query_;
  NoteList* list_;
  Provider provider_;
  std::optional<ListItem> choice_;
};

}  // namespace mandua::gui
