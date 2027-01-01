#include "desktop/device_dialog.h"

#include <wx/clipbrd.h>
#include <wx/sizer.h>

#include "desktop/language.h"
#include "desktop/sketch_panel.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"

namespace mandua::gui {
namespace {

constexpr int kWidth = 480;

wxString Bullets() {
  return "mandua://" + wxString(wxUniChar(0x2022), 24);
}

}  // namespace

DeviceDialog::DeviceDialog(wxWindow* parent, const std::filesystem::path& root)
    : wxDialog(parent, wxID_ANY, Tr("Devices")), root_(root) {
  MatchTitleBar(this);
  // Controls created below inherit it.
  SetFont(UiFont(10));
  auto* title = new wxStaticText(this, wxID_ANY,
                                 Tr("Type this code on the other computer"));
  title->SetFont(UiFont(14, wxFONTWEIGHT_BOLD));
  auto* help = new wxStaticText(this, wxID_ANY, Tr(sync::kDeviceHelp));
  help->Wrap(Px(this, kWidth));
  field_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                          wxSize(-1, Px(this, 78)),
                          wxTE_READONLY | wxTE_MULTILINE | wxTE_CHARWRAP);
  field_->SetMargins(wxPoint(Px(this, 10), Px(this, 6)));
  // There is a button to copy it.
  field_->DisableFocusFromKeyboard();
  status_ = new wxStaticText(this, wxID_ANY, "");

  show_ = new wxButton(this, wxID_ANY, Tr("Show"));
  show_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    const bool shown = field_->GetValue() == code_;
    field_->SetValue(shown ? Bullets() : code_);
    show_->SetLabel(shown ? Tr("Show") : Tr("Hide"));
  });
  again_ = new wxButton(this, wxID_ANY, Tr("Try Again"));
  again_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Ask();
  });
  copy_ = new wxButton(this, wxID_ANY, Tr("Copy"));
  copy_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (wxTheClipboard->Open()) {
      wxTheClipboard->SetData(new wxTextDataObject(code_));
      wxTheClipboard->Close();
      copy_->SetLabel(Tr("Copied"));
    }
  });
  auto* close = new wxButton(this, wxID_CANCEL, Tr("Close"));

  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(show_);
  buttons->Add(again_);
  buttons->AddStretchSpacer(1);
  buttons->Add(copy_, 0, wxRIGHT, Px(this, 8));
  buttons->Add(close);
  auto* column = new wxBoxSizer(wxVERTICAL);
  column->SetMinSize(Px(this, kWidth), -1);
  column->Add(new SketchPanel(this, Sketch::kCodeFromComputer), 0,
              wxEXPAND | wxBOTTOM, Px(this, 12));
  column->Add(title, 0, wxBOTTOM, Px(this, 10));
  column->Add(help, 0, wxBOTTOM, Px(this, 16));
  column->Add(field_, 0, wxEXPAND | wxBOTTOM, Px(this, 8));
  column->Add(status_, 0, wxEXPAND | wxBOTTOM, Px(this, 20));
  column->Add(buttons, 0, wxEXPAND);
  auto* margin = new wxBoxSizer(wxVERTICAL);
  margin->Add(column, 1, wxEXPAND | wxALL, Px(this, 24));
  SetSizer(margin);
  Ask();
  CentreOnParent();
}

void DeviceDialog::Ask() {
  // Waits for the one before, which has answered.
  invitation_.reset();
  invitation_ = std::make_unique<sync::Invitation>(root_, [this] {
    // Called on another thread.
    CallAfter([this] {
      Follow();
    });
  });
  Follow();
}

void DeviceDialog::Follow() {
  const auto state = invitation_->State();
  const bool ready = !state.code.empty();
  code_ = Utf(state.code);
  field_->SetValue(ready ? Bullets() : wxString());
  status_->SetForegroundColour(state.error.empty() ? Colours().muted
                                                   : Colours().warning);
  status_->SetLabel(state.busy ? Tr("Making a code…") : Utf(state.error));
  status_->Wrap(Px(this, kWidth));
  show_->Show(ready || state.busy);
  show_->Enable(ready);
  copy_->Enable(ready);
  again_->Show(!ready && !state.busy);
  FitDialog(this);
  if (ready) {
    copy_->SetDefault();
    copy_->SetFocus();
  }
}

}  // namespace mandua::gui
