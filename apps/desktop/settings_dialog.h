#pragma once

#include <wx/dialog.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

#include "mandua/settings.h"
#include "mandua/workspace.h"

#include "desktop/scroll.h"

namespace mandua::gui {

class SectionList;

/** @brief Every desktop preference, in sections, applied as soon as it changes.
 */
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
  struct Section {
    wxString name;
    wxFlexGridSizer* grid;
    // Hides again what does not apply, as showing a section shows it all.
    std::function<void()> shown;
  };

  void AddTrash(Section& section, Workspace& workspace);
  void AddPdf(Section& section, const std::filesystem::path& notes);
  void ShowSection(std::size_t which);
  // Measures everything again, as when the zoom changes.
  void Rescale();
  // Makes room for what the section in sight has now.
  void Grow();
  void FitTo(const wxSize& content);

  std::vector<Section> sections_;
  std::size_t section_ = 0;
  wxSize content_;
  SectionList* list_ = nullptr;
  wxScrolledWindow* body_;
  std::unique_ptr<Glide> glide_;
};

}  // namespace mandua::gui
