#pragma once

#include <wx/stc/stc.h>

#include <functional>
#include <string>
#include <string_view>

#include "mandua/vim.h"

namespace mandua::gui {

/** @brief Distraction-free Markdown editor with a centred writing column. */
class Editor : public wxStyledTextCtrl {
 public:
  /** @brief Creates an empty editor.
   * @param parent Owning window.
   */
  explicit Editor(wxWindow* parent);

  /** @brief Replaces the document and forgets undo history.
   * @param contents Note bytes; kept exactly.
   * @param read_only Whether typing is refused.
   */
  void Load(const std::string& contents, bool read_only);

  /** @brief Gets the document.
   * @return Exact bytes of the edited note.
   */
  [[nodiscard]] std::string Bytes();

  /** @brief Turns modal Vim keys on or off.
   * @param enabled Whether to use them.
   */
  void SetVim(bool enabled);

  /** @brief Gets the Vim mode to show.
   * @return Mode name, empty when Vim keys are off.
   */
  [[nodiscard]] wxString ModeName() const;

  /** @brief Tells whether `Esc` has a meaning for Vim right now.
   * @return True while inserting or selecting.
   */
  [[nodiscard]] bool Modal() const;

  /** @brief Sets a callback run whenever the Vim mode changes.
   * @param callback New callback.
   */
  void OnModeChange(std::function<void()> callback);

 private:
  void ApplyStyles();
  void CentreColumn();
  bool Feed(std::string_view key);
  void HandleKeyDown(wxKeyEvent& event);
  void HandleChar(wxKeyEvent& event);
  void LeaveModes();
  void Restore(VimResult::History history);
  void ShowMode();

  Vim vim_;
  bool vim_enabled_ = false;
  bool restoring_ = false;
  int restored_at_ = -1;
  std::function<void()> mode_changed_;
};

}  // namespace mandua::gui
