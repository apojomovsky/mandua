#pragma once

#include <wx/dialog.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>

#include <filesystem>
#include <functional>
#include <memory>

#include "mandua/settings.h"
#include "mandua/workspace.h"

#include "desktop/scroll.h"

namespace mandua::gui {

/** @brief Every desktop preference, applied as soon as it changes. */
class SettingsDialog : public wxDialog {
 public:
  /** @brief Creates the dialog.
   * @param parent Window to centre on.
   * @param settings Preferences to edit; must outlive the dialog.
   * @param notes Notes directory, which has the format of PDF files.
   * @param workspace The notes there, whose trash keeps things for some time.
   * @param apply Called after every change.
   * @param set_up_sync Called to connect to a server, with this dialog.
   */
  SettingsDialog(wxWindow* parent, Settings& settings,
                 const std::filesystem::path& notes, Workspace& workspace,
                 std::function<void()> apply,
                 std::function<void(wxWindow*)> set_up_sync);

 private:
  void AddTrash(wxFlexGridSizer* grid, Workspace& workspace);
  void AddPdf(wxFlexGridSizer* grid, const std::filesystem::path& notes);
  void Rescale();

  wxScrolledWindow* body_;
  std::unique_ptr<Glide> glide_;
};

}  // namespace mandua::gui
