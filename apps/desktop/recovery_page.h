#pragma once

#include <wx/button.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <filesystem>
#include <functional>

namespace mandua::gui {

/** @brief Saves a recovery key: as a page to print or, for who prefers it, to
 * write down. Its buttons are the only ones of that step. */
class RecoveryPage : public wxPanel {
 public:
  /** @brief Creates the page, without a key yet.
   * @param parent Window it belongs to.
   * @param root Notes directory, which the page must not be saved into.
   * @param say Tells something, and whether it is a warning.
   * @param saved Called once the key is saved, or the user has it.
   */
  RecoveryPage(wxWindow* parent, std::filesystem::path root,
               std::function<void(const wxString&, bool)> say,
               std::function<void()> saved);

  /** @brief Takes a key, and offers the page again.
   * @param key Recovery key.
   */
  void SetKey(const wxString& key);

  /** @brief Puts the focus where it is saved. */
  void SetFocus() override;

 private:
  void ShowKey(bool shown);
  void SaveSheet();

  const std::filesystem::path root_;
  const std::function<void(const wxString&, bool)> say_;
  const std::function<void()> saved_;
  wxStaticText* help_;
  wxTextCtrl* key_;
  wxButton* swap_;
  wxButton* copy_;
  wxButton* next_;
};

}  // namespace mandua::gui
