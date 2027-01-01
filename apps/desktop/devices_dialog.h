#pragma once

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/stattext.h>

#include <filesystem>
#include <string>

#include "mandua/sync/devices.h"

#include "desktop/device_rows.h"

namespace mandua::gui {

/** @brief Shows the devices that share the notes, names them and removes them.
 */
class DevicesDialog : public wxDialog {
 public:
  /** @brief Creates the dialog, which asks the server at once.
   * @param parent Owning window.
   * @param root Notes directory, connected to a server.
   */
  DevicesDialog(wxWindow* parent, const std::filesystem::path& root);

  /** @brief Shows it until closed.
   * @return Whether the user asked to add a device.
   */
  bool ShowThem() { return ShowModal() == wxID_ADD; }

 private:
  void Follow();
  void ChangeAway();
  void Rename(const sync::Device& device);
  void Remove(const sync::Device& device);

  const std::filesystem::path root_;
  DeviceRows* rows_;
  wxStaticText* dot_;
  wxStaticText* status_;
  wxStaticText* away_;
  wxButton* change_;
  wxButton* add_;
  // Last, so that it stops before what it tells goes away.
  sync::DeviceList list_;
};

}  // namespace mandua::gui
