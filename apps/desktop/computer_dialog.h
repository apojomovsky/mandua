#pragma once

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/stattext.h>

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include "mandua/sync/computer_connection.h"

namespace mandua::gui {

class SketchPanel;

/** @brief Connects this computer to the one that showed a short code. It ends
 * with `wxID_RETRY` if another code is needed. */
class ComputerDialog : public wxDialog {
 public:
  /** @brief Creates the dialog, which asks the other computer at once.
   * @param parent Owning window.
   * @param root Notes directory.
   * @param code Code, whole.
   * @param configured Called once the directory can be synchronized.
   */
  ComputerDialog(wxWindow* parent, const std::filesystem::path& root,
                 const std::string& code, std::function<void()> configured);

 private:
  void Follow();
  void Next();
  void Leave();

  const std::function<void()> configured_;
  std::optional<sync::ComputerStep> step_;
  bool told_ = false;

  SketchPanel* sketch_;
  wxStaticText* title_;
  wxStaticText* explanation_;
  wxStaticText* number_;
  wxStaticText* status_;
  wxButton* cancel_;
  wxButton* next_;
  // Last, so that it stops before what it tells goes away.
  sync::ComputerConnection connection_;
};

}  // namespace mandua::gui
