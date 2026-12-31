#pragma once

#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/timer.h>

#include <filesystem>
#include <functional>
#include <optional>
#include <vector>

#include "mandua/settings.h"

#include "desktop/markdown_view.h"
#include "desktop/note_list.h"
#include "desktop/popup.h"
#include "desktop/scroll.h"

namespace mandua::gui {

/** @brief Keyboard-first overlay: a query box above matching rows. */
class Palette : public Popup {
 public:
  /** @brief Produces the rows for a query. */
  using Provider = std::function<std::vector<ListItem>(const wxString&)>;
  /** @brief Shows a note formatted in a view. */
  using Peek = std::function<void(MarkdownView&, const ListItem&)>;

  /** @brief What it needs to show the selected note beside the list. */
  struct Preview {
    /** @brief Notes directory. */
    std::filesystem::path root;
    /** @brief Preferences; must outlive the overlay. */
    const Settings& settings;
    /** @brief Fills the view. */
    Peek show;
  };

  /** @brief Creates the overlay near the top of its parent.
   * @param parent Window to cover.
   * @param hint Placeholder of the query box.
   * @param provider Called on every query change.
   * @param initial Text already in the query box, selected.
   * @param preview What to show beside the list, unless it lists commands.
   */
  Palette(wxWindow* parent, const wxString& hint, Provider provider,
          const wxString& initial = "",
          std::optional<Preview> preview = std::nullopt);

  /** @brief Puts the cursor after the initial text so typing extends it. */
  void ContinueTyping() { query_->SetInsertionPointEnd(); }

  /** @brief Selects only the end of the initial text, to type over it.
   * @param from Where that begins.
   */
  void SelectFrom(long from) { query_->SetSelection(from, -1); }

  /** @brief Leaves room for few rows only, as when asking for a name.
   * @param rows How many.
   */
  void Shrink(int rows);

  /** @brief Shows the overlay until a row is chosen or it is dismissed.
   * @return The chosen row, or an empty optional.
   */
  std::optional<ListItem> Choose();

  /** @brief Goes between two kinds of things with keys.
   * @param other Gets what to ask for after a key, given what is asked now:
   * nothing if the key is not for that, and the same if it closes the pop-up.
   */
  void SwitchWith(std::function<std::optional<wxString>(const wxKeyEvent& key,
                                                        const wxString& query)>
                      other) {
    other_ = std::move(other);
  }

 private:
  void RefreshRows();
  void Step(int delta);
  void Arrange();
  void ShowSelected();

  wxTextCtrl* query_;
  wxStaticText* hint_;
  // As many as fit in the usual size, if 0.
  int rows_ = 0;
  // Rows that the last answer of the provider had.
  int count_ = 0;
  NoteList* list_;
  // Only with something to show beside the list.
  wxWindow* divider_ = nullptr;
  SmoothView* peek_view_ = nullptr;
  MarkdownView* peek_ = nullptr;
  Provider provider_;
  std::optional<Preview> preview_;
  // Formatting waits for a pause, so that arrowing through the list is fast.
  wxTimer pause_;
  std::optional<ListItem> choice_;
  std::function<std::optional<wxString>(const wxKeyEvent&, const wxString&)>
      other_;
};

}  // namespace mandua::gui
