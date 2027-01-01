#pragma once

#include <wx/checkbox.h>
#include <wx/panel.h>
#include <wx/textctrl.h>

#include <filesystem>
#include <functional>

namespace mandua::gui {

/** @brief Shows a recovery key, and ways to save it. */
class RecoveryPage : public wxPanel {
 public:
  /** @brief Creates the page, without a key yet.
   * @param parent Owning dialog.
   * @param root Notes directory, where the sheet may not go.
   * @param say Tells the user something, and whether it is a warning.
   * @param changed Called when the user says that it was saved, or not.
   */
  RecoveryPage(wxWindow* parent, std::filesystem::path root,
               std::function<void(const wxString&, bool)> say,
               std::function<void()> changed);

  /** @brief Shows a key.
   * @param key Recovery key; empty to forget it.
   */
  void SetKey(const wxString& key) { key_->SetValue(key); }

  /** @brief Tells whether the user said that it was saved.
   * @return Whether they did.
   */
  [[nodiscard]] bool IsSaved() const { return saved_->GetValue(); }

  /** @brief Puts the focus where the user says so. */
  void SetFocus() override { saved_->SetFocus(); }

 private:
  void SaveSheet();

  const std::filesystem::path root_;
  const std::function<void(const wxString&, bool)> say_;
  wxTextCtrl* key_;
  wxCheckBox* saved_;
};

}  // namespace mandua::gui
