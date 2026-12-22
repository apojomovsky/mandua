#pragma once

#include <wx/stc/stc.h>

#include <string>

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

 private:
  void ApplyStyles();
  void CentreColumn();
};

}  // namespace mandua::gui
