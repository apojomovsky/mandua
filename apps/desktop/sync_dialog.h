#pragma once

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/dialog.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <filesystem>
#include <functional>

#include "mandua/sync/auto_sync.h"
#include "mandua/sync/setup.h"

namespace mandua::gui {

/** @brief Connects a notes directory to a server, step by step. */
class SyncDialog : public wxDialog {
 public:
  /** @brief Creates the dialog.
   * @param parent Owning window.
   * @param root Notes directory to configure.
   * @param configured Called once the directory can be synchronized, which
   * the dialog then waits to be told about.
   * @param stay_open Whether the app goes on with its window closed, which the
   * user can change at the end; null where it cannot.
   */
  SyncDialog(wxWindow* parent, const std::filesystem::path& root,
             std::function<void()> configured, bool* stay_open);

  /** @brief Shows how the first synchronization goes.
   * @param status News of the synchronization.
   */
  void ShowProgress(const sync::AutoStatus& status);

 private:
  wxTextCtrl* Field(wxWindow* page, const wxString& label, long style = 0);
  void Follow();
  void Enter(const sync::SetupState& state);
  void Next();
  void Swap();
  void Leave();
  void Say(const wxString& text, bool warning);
  void SaveSheet();

  const std::filesystem::path root_;
  const std::function<void()> configured_;
  sync::SetupStep step_ = sync::SetupStep::kServer;
  bool advanced_ = false;
  bool told_ = false;
  bool busy_ = false;
  wxWindow* focused_ = nullptr;
  // It may end while the recovery key is still being saved.
  sync::AutoStatus progress_;

  wxStaticText* title_;
  wxStaticText* explanation_;
  wxPanel* code_page_;
  wxPanel* address_page_;
  wxPanel* unlock_page_;
  wxPanel* create_page_;
  wxPanel* recovery_page_;
  wxCheckBox* stay_ = nullptr;
  wxTextCtrl* code_;
  wxTextCtrl* url_;
  wxTextCtrl* token_;
  wxCheckBox* allow_http_;
  wxTextCtrl* secret_;
  wxTextCtrl* passphrase_;
  wxTextCtrl* repeated_;
  wxTextCtrl* recovery_;
  wxCheckBox* saved_;
  wxStaticText* status_;
  wxButton* swap_;
  wxButton* cancel_;
  wxButton* home_;
  wxButton* next_;
  // Last, so that it stops before what it tells goes away.
  sync::Setup setup_;
};

}  // namespace mandua::gui
