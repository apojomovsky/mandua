#pragma once

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/dialog.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <thread>

#include "mandua/sync/sync.h"

namespace mandua::gui {

/** @brief Connects a notes directory to a server, step by step. */
class SyncDialog : public wxDialog {
 public:
  /** @brief Creates the dialog.
   * @param parent Window to centre on.
   * @param root Notes directory.
   */
  SyncDialog(wxWindow* parent, std::filesystem::path root);

  /** @brief Abandons any request still running. */
  ~SyncDialog() override;

  /** @brief Tells whether the directory was configured, however it closed.
   * @return True if synchronization can start.
   */
  [[nodiscard]] bool Configured() const { return configured_; }

 private:
  /** @brief What the dialog is asking for. */
  enum class Step { kServer, kUnlock, kCreate, kRecovery };

  wxTextCtrl* Field(wxWindow* page, const wxString& label, long style = 0);
  void Go(Step step);
  void Next();
  void Connect();
  void Unlock();
  void Create();
  void Save(const sync::VaultKey& key);
  // Runs `work` off the interface thread, then `done` if it did not throw.
  void Background(std::function<void()> work, std::function<void()> done,
                  bool cancellable);
  void Busy(bool busy, bool cancellable = true);
  void Fail(const wxString& reason);
  [[nodiscard]] bool MayClose() const;

  const std::filesystem::path root_;
  sync::DeviceConfig config_;
  std::unique_ptr<sync::Remote> remote_;
  std::thread worker_;
  Step step_ = Step::kServer;
  bool busy_ = false;
  bool cancellable_ = true;
  bool configured_ = false;
  wxWindow* focused_ = nullptr;

  wxPanel* server_page_;
  wxPanel* unlock_page_;
  wxPanel* create_page_;
  wxPanel* recovery_page_;
  wxTextCtrl* url_;
  wxTextCtrl* token_;
  wxCheckBox* allow_http_;
  wxTextCtrl* secret_;
  wxTextCtrl* passphrase_;
  wxTextCtrl* repeated_;
  wxTextCtrl* recovery_;
  wxCheckBox* saved_;
  wxStaticText* status_;
  wxButton* cancel_;
  wxButton* next_;
};

}  // namespace mandua::gui
