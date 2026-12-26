#pragma once

#include <wx/dialog.h>
#include <wx/window.h>

#include <string>

namespace mandua::gui {

/** @brief Shows the code that connects another device, hidden until asked. */
class DeviceDialog : public wxDialog {
 public:
  /** @brief Creates the dialog.
   * @param parent Owning window.
   * @param code Connection code.
   */
  DeviceDialog(wxWindow* parent, const std::string& code);
};

}  // namespace mandua::gui
