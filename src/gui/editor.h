#pragma once

#include <wx/dnd.h>
#include <wx/stc/stc.h>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mandua/settings.h"
#include "mandua/vim.h"

namespace mandua::gui {

/** @brief Distraction-free Markdown editor with a centred writing column. */
class Editor : public wxStyledTextCtrl {
 public:
  /** @brief Creates an empty editor.
   * @param parent Owning window.
   * @param settings Appearance and editing preferences.
   */
  Editor(wxWindow* parent, const Settings& settings);

  /** @brief Applies preferences and the current theme.
   * @param settings Appearance and editing preferences.
   */
  void ApplyAppearance(const Settings& settings);

  /** @brief Selects the next occurrence of a text, wrapping around.
   * @param needle Text to find, ignoring case.
   * @param forward Whether to search towards the end.
   * @return False if the note does not contain it.
   */
  bool Find(const wxString& needle, bool forward);

  /** @brief Takes over the Vim register of another editor.
   * @param other Source of the register.
   */
  void TakeRegister(const Editor& other) { vim_.TakeRegister(other.vim_); }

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

  /** @brief Sets what wiki links do.
   * @param follow Receives the target of a Ctrl+clicked link.
   * @param names Supplies the targets offered after `[[` is typed.
   */
  void OnLinks(std::function<void(const std::string&)> follow,
               std::function<std::vector<std::string>()> names) {
    follow_ = std::move(follow);
    names_ = std::move(names);
  }

  /** @brief Gets the wiki link around a position.
   * @param position Byte offset.
   * @return Its target, or an empty optional.
   */
  [[nodiscard]] std::optional<std::string> LinkAt(int position);

  /** @brief Colours the wiki links; call after the text changes. */
  void MarkLinks();

  /** @brief Sets how files get into the note.
   * @param paste Tries to paste files or a picture; false pastes text instead.
   * @param drop Receives files dropped at the cursor.
   */
  void OnAttach(std::function<bool()> paste,
                std::function<void(const wxArrayString&)> drop) {
    paste_ = std::move(paste);
    drop_ = std::move(drop);
  }

 private:
  class Drop;

  void ApplyStyles(const Settings& settings);
  void CentreColumn();
  void OfferNames();
  void CloseLink();
  bool Feed(std::string_view key);
  void HandleKeyDown(wxKeyEvent& event);
  void HandleChar(wxKeyEvent& event);
  void LeaveModes();
  void Restore(VimResult::History history);
  void ShowMode();

  int line_width_ = 760;
  bool line_numbers_ = false;
  Vim vim_;
  bool vim_enabled_ = false;
  bool restoring_ = false;
  int restored_at_ = -1;
  std::function<void()> mode_changed_;
  std::function<void(const std::string&)> follow_;
  std::function<std::vector<std::string>()> names_;
  std::function<bool()> paste_;
  std::function<void(const wxArrayString&)> drop_;
};

}  // namespace mandua::gui
