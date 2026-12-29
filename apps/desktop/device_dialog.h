#pragma once

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <filesystem>
#include <memory>
#include <string>

#include "mandua/sync/setup.h"

namespace mandua::gui {

/** @brief Makes and shows the code that connects another device, hidden until
 * asked. */
class DeviceDialog : public wxDialog {
 public:
  /** @brief Creates the dialog, which asks the server for a code at once.
   * @param parent Owning window.
   * @param root Notes directory, connected to a server.
   */
  DeviceDialog(wxWindow* parent, const std::filesystem::path& root);

 private:
  void Ask();
  void Follow();

  const std::filesystem::path root_;
  wxString code_;
  wxTextCtrl* field_;
  wxStaticText* status_;
  wxButton* show_;
  wxButton* copy_;
  wxButton* again_;
  // Last, so that it ends before what it tells goes away.
  std::unique_ptr<sync::Invitation> invitation_;
};

}  // namespace mandua::gui
