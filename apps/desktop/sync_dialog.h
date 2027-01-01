#pragma once

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <filesystem>
#include <functional>
#include <string>

#include "mandua/sync/auto_sync.h"
#include "mandua/sync/setup.h"

namespace mandua::gui {

class RecoveryPage;
class SketchPanel;

/** @brief Connects a notes directory with a code, step by step. It ends with
 * `wxID_RETRY` if somebody wants to begin again from this computer. */
class SyncDialog : public wxDialog {
 public:
  /** @brief Creates the dialog.
   * @param parent Owning window.
   * @param root Notes directory to configure.
   * @param configured Called once the directory can be synchronized, which
   * the dialog then waits to be told about.
   */
  SyncDialog(wxWindow* parent, const std::filesystem::path& root,
             std::function<void()> configured);

  /** @brief Gets the code of a computer that is beside this one, if one was
   * given; the dialog then ended with `wxID_FORWARD`.
   * @return Code, whole.
   */
  [[nodiscard]] const std::string& ShortCode() const { return short_code_; }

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

  const std::filesystem::path root_;
  const std::function<void()> configured_;
  sync::SetupStep step_ = sync::SetupStep::kServer;
  std::string short_code_;
  bool told_ = false;
  bool busy_ = false;
  wxWindow* focused_ = nullptr;
  // It may end while the recovery key is still being saved.
  sync::AutoStatus progress_;

  SketchPanel* sketch_;
  wxStaticText* title_;
  wxStaticText* explanation_;
  wxPanel* code_page_;
  wxPanel* unlock_page_;
  wxPanel* create_page_;
  RecoveryPage* recovery_page_;
  wxTextCtrl* code_;
  wxTextCtrl* secret_;
  wxTextCtrl* passphrase_;
  wxStaticText* status_;
  wxButton* swap_;
  wxButton* cancel_;
  wxButton* home_;
  wxButton* next_;
  // Last, so that it stops before what it tells goes away.
  sync::Setup setup_;
};

}  // namespace mandua::gui
