#pragma once

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <filesystem>
#include <optional>

#include "mandua/sync/server_setup.h"

namespace mandua::gui {

class RecoveryPage;
class SketchPanel;

/** @brief Sets up a computer that is always on, step by step. The work is not
 * of the window, which can be closed and opened again meanwhile. */
class ServerDialog : public wxDialog {
 public:
  /** @brief Creates the dialog. It ends with `wxID_OK` once it is done, and
   * with `wxID_RETRY` to give a code instead.
   * @param parent Owning window.
   * @param root Notes directory.
   * @param setup What does the work, which outlives the dialog.
   */
  ServerDialog(wxWindow* parent, const std::filesystem::path& root,
               sync::ServerSetup& setup);

  /** @brief Shows where the work is; to be called when it changes. */
  void Follow();

 private:
  wxTextCtrl* Field(wxWindow* page, const wxString& label, long style);
  void Enter(const sync::ServerSetupState& state);
  void Next();
  void Install(bool anew);
  void Leave();
  void Say(const wxString& text, bool warning);

  const std::filesystem::path root_;
  sync::ServerSetup& setup_;
  std::optional<sync::ServerStep> step_;

  SketchPanel* sketch_;
  wxStaticText* title_;
  wxStaticText* explanation_;
  wxPanel* create_page_;
  RecoveryPage* recovery_page_;
  wxPanel* place_page_;
  wxTextCtrl* passphrase_;
  wxTextCtrl* host_;
  wxTextCtrl* user_;
  wxTextCtrl* password_;
  wxStaticText* lines_;
  wxStaticText* status_;
  wxButton* guide_;
  wxButton* code_;
  wxButton* anew_;
  wxButton* cancel_;
  wxButton* next_;
};

}  // namespace mandua::gui
