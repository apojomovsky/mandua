#include "desktop/device_dialog.h"

#include <wx/button.h>
#include <wx/clipbrd.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "mandua/sync/setup.h"

#include "desktop/theme.h"

namespace mandua::gui {
namespace {

constexpr int kWidth = 480;

}  // namespace

DeviceDialog::DeviceDialog(wxWindow* parent, const std::string& code)
    : wxDialog(parent, wxID_ANY, "Add Another Device") {
  // Controls created below inherit it.
  SetFont(UiFont(10));
  const auto text = wxString::FromUTF8(code.data(), code.size());
  const auto hidden =
      "mandua://" + wxString(wxUniChar(0x2022), 24);  // Bullets.
  auto* title = new wxStaticText(this, wxID_ANY, "Add another device");
  title->SetFont(UiFont(14, wxFONTWEIGHT_BOLD));
  auto* help = new wxStaticText(
      this, wxID_ANY,
      wxString::FromUTF8(sync::kDeviceHelp.data(), sync::kDeviceHelp.size()));
  help->Wrap(Px(this, kWidth));
  auto* field = new wxTextCtrl(this, wxID_ANY, hidden, wxDefaultPosition,
                               wxSize(-1, Px(this, 60)),
                               wxTE_READONLY | wxTE_MULTILINE | wxTE_CHARWRAP);

  auto* show = new wxButton(this, wxID_ANY, "Show");
  show->Bind(wxEVT_BUTTON, [show, field, text, hidden](wxCommandEvent&) {
    const bool shown = field->GetValue() == text;
    field->SetValue(shown ? hidden : text);
    show->SetLabel(shown ? "Show" : "Hide");
  });
  auto* copy = new wxButton(this, wxID_ANY, "Copy");
  copy->Bind(wxEVT_BUTTON, [copy, text](wxCommandEvent&) {
    if (wxTheClipboard->Open()) {
      wxTheClipboard->SetData(new wxTextDataObject(text));
      wxTheClipboard->Close();
      copy->SetLabel("Copied");
    }
  });
  auto* close = new wxButton(this, wxID_CANCEL, "Close");

  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(show);
  buttons->AddStretchSpacer(1);
  buttons->Add(copy, 0, wxRIGHT, Px(this, 8));
  buttons->Add(close);
  auto* column = new wxBoxSizer(wxVERTICAL);
  column->Add(title, 0, wxBOTTOM, Px(this, 10));
  column->Add(help, 0, wxBOTTOM, Px(this, 16));
  column->Add(field, 0, wxEXPAND | wxBOTTOM, Px(this, 24));
  column->Add(buttons, 0, wxEXPAND);
  auto* margin = new wxBoxSizer(wxVERTICAL);
  margin->Add(column, 1, wxEXPAND | wxALL, Px(this, 24));
  SetSizerAndFit(margin);
  CentreOnParent();
  copy->SetDefault();
  copy->SetFocus();
}

}  // namespace mandua::gui
