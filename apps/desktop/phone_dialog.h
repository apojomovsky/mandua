#pragma once

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include "mandua/qr.h"
#include "mandua/sync/phone_connection.h"

namespace mandua::gui {

class RecoveryPage;
class SketchPanel;

/** @brief Connects a phone that is beside the computer, step by step. */
class PhoneDialog : public wxDialog {
 public:
  /** @brief What it is for. */
  enum class Purpose {
    /** @brief A phone. */
    kPhone,
    /** @brief A phone, beginning again from this computer. */
    kAnew,
    /** @brief Only to share the notes of this computer, which it does until it
     * goes away. */
    kShare,
  };

  /** @brief Creates the dialog.
   * @param parent Owning window.
   * @param root Notes directory.
   * @param configured Called once the directory can be synchronized, if it
   * could not before.
   * @param purpose What it is for.
   */
  PhoneDialog(wxWindow* parent, const std::filesystem::path& root,
              std::function<void()> configured,
              Purpose purpose = Purpose::kPhone);

 private:
  wxTextCtrl* Field(wxWindow* page, const wxString& label, long style);
  void PaintCode();
  void Follow();
  void Enter(const sync::PhoneState& state);
  void Next();
  void Leave();
  void Say(const wxString& text, bool warning);

  const std::filesystem::path root_;
  const std::function<void()> configured_;
  const Purpose purpose_;
  std::optional<sync::PhoneStep> step_;
  // What is shown of the code, to draw it only when it is another.
  std::string link_;
  bool typing_ = false;
  bool told_;
  // The number that was given last.
  wxString tried_;
  std::optional<QrCode> picture_;

  SketchPanel* sketch_;
  wxStaticText* title_;
  wxStaticText* explanation_;
  wxPanel* unlock_page_;
  wxPanel* create_page_;
  RecoveryPage* recovery_page_;
  wxPanel* code_page_;
  wxPanel* number_page_;
  wxTextCtrl* secret_;
  wxTextCtrl* passphrase_;
  wxPanel* drawing_;
  wxStaticText* typed_;
  wxTextCtrl* number_;
  wxStaticText* status_;
  wxButton* swap_;
  wxButton* cancel_;
  wxButton* next_;
  // Last, so that it stops before what it tells goes away.
  sync::PhoneConnection connection_;
};

}  // namespace mandua::gui
