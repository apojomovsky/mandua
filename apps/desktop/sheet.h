#pragma once

#include <wx/panel.h>
#include <wx/sizer.h>

namespace mandua::gui {

/** @brief What the notes are on: a surface with round corners on the darker
 * background of the window. */
class Sheet : public wxPanel {
 public:
  /** @brief Creates an empty sheet.
   * @param parent Owning window, with the background of the sidebar.
   */
  explicit Sheet(wxWindow* parent);

  /** @brief Sets what it holds.
   * @param content Layout of its children.
   */
  void SetContent(wxSizer* content);

  /** @brief Adopts the current theme and zoom. */
  void Restyle();

 private:
  void Paint();

  wxSizerItem* content_ = nullptr;
};

}  // namespace mandua::gui
