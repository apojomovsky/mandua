#pragma once

#include <wx/dialog.h>

namespace mandua::gui {

/** @brief Shows the version of the app and of what it was built with. */
class AboutDialog : public wxDialog {
 public:
  /** @brief Creates the dialog.
   * @param parent Window to centre on.
   */
  explicit AboutDialog(wxWindow* parent);
};

}  // namespace mandua::gui
