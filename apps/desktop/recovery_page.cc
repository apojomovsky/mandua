#include "desktop/recovery_page.h"

#include <wx/button.h>
#include <wx/clipbrd.h>
#include <wx/filedlg.h>
#include <wx/sizer.h>
#include <wx/utils.h>

#include <exception>
#include <utility>

#include "mandua/files.h"
#include "mandua/notes_folder.h"
#include "mandua/recovery_sheet.h"

#include "desktop/exporter.h"
#include "desktop/language.h"
#include "desktop/question.h"
#include "desktop/theme.h"

namespace mandua::gui {

RecoveryPage::RecoveryPage(wxWindow* parent, std::filesystem::path root,
                           std::function<void(const wxString&, bool)> say,
                           std::function<void()> saved)
    : wxPanel(parent),
      root_(std::move(root)),
      say_(std::move(say)),
      saved_(std::move(saved)) {
  auto* column = new wxBoxSizer(wxVERTICAL);
  SetSizer(column);
  help_ = new wxStaticText(this, wxID_ANY,
                           Tr("Write down this key. It helps just the same."));
  column->Add(help_, 0, wxBOTTOM, Px(this, 10));
  key_ =
      new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                     wxSize(-1, Px(this, 78)), wxTE_READONLY | wxTE_MULTILINE);
  key_->SetMargins(wxPoint(Px(this, 10), Px(this, 6)));
  // It may be copied by hand, and there each letter is unlike any digit.
  wxFont plain = UiFont(11);
  plain.SetFaceName("JetBrains Mono");
  key_->SetFont(plain);
  // There is a button to copy it.
  key_->DisableFocusFromKeyboard();
  column->Add(key_, 0, wxEXPAND | wxBOTTOM, Px(this, 14));
  swap_ = new wxButton(this, wxID_ANY, Tr("Show the Key Instead"));
  swap_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    ShowKey(!key_->IsShown());
    say_("", /*warning=*/false);
    SetFocus();
  });
  copy_ = new wxButton(this, wxID_ANY, Tr("Copy"));
  copy_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (wxTheClipboard->Open()) {
      wxTheClipboard->SetData(new wxTextDataObject(key_->GetValue()));
      wxTheClipboard->Close();
      say_(Tr("Recovery key copied"), /*warning=*/false);
    }
  });
  next_ = new wxButton(this, wxID_ANY, Tr("Save the Sheet..."));
  next_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (key_->IsShown()) return saved_();
    SaveSheet();
  });
  auto* ways = new wxBoxSizer(wxHORIZONTAL);
  ways->Add(swap_);
  ways->AddStretchSpacer(1);
  ways->Add(copy_, 0, wxRIGHT, Px(this, 8));
  ways->Add(next_);
  column->Add(ways, 0, wxEXPAND | wxBOTTOM, Px(this, 14));
  ShowKey(false);
}

void RecoveryPage::SetKey(const wxString& key) {
  key_->SetValue(key);
  ShowKey(false);
}

void RecoveryPage::SetFocus() {
  next_->SetDefault();
  next_->SetFocus();
}

void RecoveryPage::ShowKey(bool shown) {
  help_->Show(shown);
  key_->Show(shown);
  copy_->Show(shown);
  swap_->SetLabel(shown ? Tr("Back") : Tr("Show the Key Instead"));
  next_->SetLabel(shown ? Tr("I Have It") : Tr("Save the Sheet..."));
  Layout();
}

void RecoveryPage::SaveSheet() {
  const auto usual = RecoverySheetPath();
  wxFileDialog dialog(this, Tr("Save Recovery Sheet"),
                      Utf(usual.parent_path().string()),
                      Utf(usual.filename().string()), "PDF|*.pdf",
                      wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (dialog.ShowModal() != wxID_OK) return;
  auto path = PathFromUtf8(dialog.GetPath().utf8_string());
  if (path.extension() != ".pdf") path += ".pdf";
  try {
    const wxBusyCursor busy;
    SaveRecoverySheet(SharedExporter(), key_->GetValue().utf8_string(), root_,
                      path);
  } catch (const std::exception& error) {
    return say_(Utf(error.what()), /*warning=*/true);
  }
  const auto told = Tr("Saved to {0}", ShortPath(path));
  say_(told, /*warning=*/false);
  Question done(
      this, Tr("Save Recovery Sheet"),
      {told, Tr("Print it and keep it on paper. Then delete the file."),
       Tr("Open"), Tr("Close")},
      /*harmless=*/true);
  if (done.Ask() && !wxLaunchDefaultApplication(Utf(path.string()))) {
    say_(Tr("No app could open {0}", ShortPath(path)), /*warning=*/true);
  }
  saved_();
}

}  // namespace mandua::gui
