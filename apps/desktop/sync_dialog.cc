#include "desktop/sync_dialog.h"

#include <wx/sizer.h>

#include <exception>
#include <string>
#include <utility>

#include "desktop/away_dialog.h"
#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/recovery_page.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"

namespace mandua::gui {
namespace {

using sync::SetupStep;

constexpr int kWidth = 480;

std::string Trimmed(const wxTextCtrl& field) {
  return field.GetValue().Strip(wxString::both).utf8_string();
}

wxPanel* Page(wxWindow* dialog) {
  auto* page = new wxPanel(dialog);
  page->SetSizer(new wxBoxSizer(wxVERTICAL));
  return page;
}

}  // namespace

wxTextCtrl* SyncDialog::Field(wxWindow* page, const wxString& label,
                              long style) {
  page->GetSizer()->Add(new wxStaticText(page, wxID_ANY, label), 0, wxBOTTOM,
                        Px(page, 4));
  auto* field = new wxTextCtrl(page, wxID_ANY, "", wxDefaultPosition,
                               wxDefaultSize, style | wxTE_PROCESS_ENTER);
  NameIt(field, label);
  field->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) {
    Next();
  });
  page->GetSizer()->Add(field, 0, wxEXPAND | wxBOTTOM, Px(page, 14));
  return field;
}

SyncDialog::SyncDialog(wxWindow* parent, const std::filesystem::path& root,
                       std::function<void()> configured, bool* stay_open)
    : wxDialog(parent, wxID_ANY, Tr("Connect an Always-On Device")),
      root_(root),
      configured_(std::move(configured)),
      setup_(root, [this] {
        // Called on another thread.
        CallAfter([this] {
          Follow();
        });
      }) {
  MatchTitleBar(this);
  // Controls created below inherit it.
  SetFont(UiFont(10));
  title_ = new wxStaticText(this, wxID_ANY, "");
  title_->SetFont(UiFont(14, wxFONTWEIGHT_BOLD));
  explanation_ = new wxStaticText(this, wxID_ANY, "");

  code_page_ = Page(this);
  code_ = Field(code_page_, Tr("Connection code"), wxTE_PASSWORD);
  code_->SetHint("mandua://...");

  address_page_ = Page(this);
  url_ = Field(address_page_, Tr("Address"));
  url_->SetHint("https://notes.example.org");
  token_ = Field(address_page_, Tr("Access token"), wxTE_PASSWORD);
  allow_http_ =
      new wxCheckBox(address_page_, wxID_ANY,
                     Tr("Allow unencrypted HTTP (trusted networks only)"));
  address_page_->GetSizer()->Add(allow_http_, 0, wxBOTTOM, Px(this, 14));

  unlock_page_ = Page(this);
  secret_ =
      Field(unlock_page_, Tr("Passphrase or recovery key"), wxTE_PASSWORD);

  create_page_ = Page(this);
  passphrase_ = Field(create_page_, Tr("Passphrase"), wxTE_PASSWORD);
  repeated_ = Field(create_page_, Tr("Repeat the passphrase"), wxTE_PASSWORD);

  recovery_page_ = new RecoveryPage(
      this, root_,
      [this](const wxString& text, bool warning) {
        Say(text, warning);
      },
      [this] {
        next_->Enable(recovery_page_->IsSaved());
      });

  if (stay_open != nullptr) {
    stay_ = new wxCheckBox(this, wxID_ANY,
                           Tr("Keep running with the window closed, so that "
                              "devices stay up to date"));
    stay_->SetValue(*stay_open);
    stay_->Bind(wxEVT_CHECKBOX, [this, stay_open](wxCommandEvent&) {
      *stay_open = stay_->GetValue();
    });
  }
  status_ = new wxStaticText(this, wxID_ANY, "");
  swap_ = new wxButton(this, wxID_ANY, Tr("Advanced"));
  swap_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Swap();
  });
  cancel_ = new wxButton(this, wxID_CANCEL, Tr("Cancel"));
  home_ = new wxButton(this, wxID_ANY, Tr("Only at Home"));
  home_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    setup_.Choose(/*relay=*/false);
    Follow();
  });
  next_ = new wxButton(this, wxID_OK, Tr("Continue"));
  next_->SetDefault();
  next_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Next();
  });
  cancel_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Leave();
  });
  Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& event) {
    if (!setup_.State().may_leave && event.CanVeto()) event.Veto();
    Leave();
  });

  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(swap_);
  buttons->AddStretchSpacer(1);
  buttons->Add(cancel_, 0, wxRIGHT, Px(this, 8));
  buttons->Add(home_, 0, wxRIGHT, Px(this, 8));
  buttons->Add(next_);
  const int side = wxLEFT | wxRIGHT;
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  // Apart, as the title is not on every page.
  sizer->AddSpacer(Px(this, 24));
  sizer->Add(title_, 0, side, Px(this, 24));
  sizer->AddSpacer(Px(this, 10));
  sizer->Add(explanation_, 0, side, Px(this, 24));
  sizer->AddSpacer(Px(this, 16));
  for (wxWindow* page :
       std::initializer_list<wxWindow*>{code_page_, address_page_, unlock_page_,
                                        create_page_, recovery_page_}) {
    sizer->Add(page, 0, wxEXPAND | side, Px(this, 24));
  }
  sizer->Add(status_, 0, wxEXPAND | side, Px(this, 24));
  if (stay_ != nullptr) {
    sizer->Add(stay_, 0, side | wxTOP, Px(this, 24));
  }
  sizer->Add(buttons, 0, wxEXPAND | wxALL, Px(this, 24));
  SetSizer(sizer);
  sizer->SetMinSize(Px(this, kWidth + 48), -1);

  wxString problem;
  try {
    const auto before = sync::LoadConfig(root);
    // A server with a code is changed by pasting another.
    if (before && before->server.fingerprint.empty()) {
      advanced_ = true;
      url_->SetValue(Utf(before->server.url));
      token_->SetValue(Utf(before->server.token));
      allow_http_->SetValue(before->server.allow_http);
    }
  } catch (const std::exception& error) {
    problem = Utf(error.what());
  }
  Enter(setup_.State());
  if (!problem.empty()) Say(problem, /*warning=*/true);
  CentreOnParent();
}

void SyncDialog::Enter(const sync::SetupState& state) {
  step_ = state.step;
  const bool server = step_ == SetupStep::kServer;
  const bool away = step_ == SetupStep::kAway;
  const bool done = step_ == SetupStep::kDone;
  const auto told = sync::TextOf(state);
  title_->SetLabel(Utf(told.title));
  // The first page is called as the window, which says it already.
  title_->Show(step_ != SetupStep::kServer);
  explanation_->SetLabel(Utf(told.explanation));
  explanation_->Wrap(Px(this, kWidth));
  code_page_->Show(server && !advanced_);
  address_page_->Show(server && advanced_);
  unlock_page_->Show(step_ == SetupStep::kUnlock);
  create_page_->Show(step_ == SetupStep::kCreate);
  recovery_page_->Show(step_ == SetupStep::kRecovery);
  recovery_page_->SetKey(Utf(state.recovery_key));
  if (stay_ != nullptr) stay_->Show(done);
  swap_->Show(server || away || state.may_return);
  home_->Show(away);
  swap_->SetLabel(away          ? Tr("How does this work?")
                  : state.again ? Tr("Use a Code")
                  : !server     ? Tr("Back")
                  : advanced_   ? Tr("Use a Code")
                                : Tr("Advanced"));
  cancel_->Show(step_ != SetupStep::kRecovery && !away && !done);
  next_->SetLabel(step_ == SetupStep::kUnlock   ? Tr("Connect")
                  : step_ == SetupStep::kCreate ? Tr("Encrypt and Connect")
                  : away                        ? Tr("Use a Relay")
                  : done                        ? Tr("Close")
                                                : Tr("Continue"));
  next_->Enable(step_ != SetupStep::kRecovery || recovery_page_->IsSaved());
  if (done) {
    ShowProgress(progress_);
  } else {
    Say("", /*warning=*/false);
  }
  wxWindow* first =
      server ? static_cast<wxWindow*>(advanced_ ? url_ : code_)
      : step_ == SetupStep::kUnlock   ? static_cast<wxWindow*>(secret_)
      : step_ == SetupStep::kCreate   ? static_cast<wxWindow*>(passphrase_)
      : step_ == SetupStep::kRecovery ? static_cast<wxWindow*>(recovery_page_)
      // Neither answer is given by somebody who only pressed Enter.
      : away ? static_cast<wxWindow*>(swap_)
             : static_cast<wxWindow*>(next_);
  first->SetFocus();
}

void SyncDialog::Next() {
  if (busy_) return;
  switch (step_) {
    case SetupStep::kServer:
      if (advanced_) {
        setup_.Connect(
            {Trimmed(*url_), Trimmed(*token_), allow_http_->GetValue()});
      } else {
        setup_.Join(code_->GetValue().utf8_string());
      }
      break;
    case SetupStep::kUnlock:
      setup_.Unlock(secret_->GetValue().utf8_string());
      break;
    case SetupStep::kCreate:
      setup_.Create(passphrase_->GetValue().utf8_string(),
                    repeated_->GetValue().utf8_string());
      break;
    case SetupStep::kRecovery:
      if (!recovery_page_->IsSaved()) return;
      setup_.ConfirmSaved();
      break;
    case SetupStep::kAway:
      setup_.Choose(/*relay=*/true);
      break;
    case SetupStep::kDone:
      return Leave();
  }
  Follow();
}

void SyncDialog::Swap() {
  if (busy_) return;
  if (step_ == SetupStep::kAway) return ShowAwayPage(this, root_);
  if (step_ == SetupStep::kServer) {
    advanced_ = !advanced_;
  } else {
    setup_.Return();
    secret_->Clear();
  }
  Enter(setup_.State());
}

void SyncDialog::Leave() {
  const auto state = setup_.State();
  if (state.may_leave) {
    EndModal(state.configured ? wxID_OK : wxID_CANCEL);
  } else if (!state.busy) {
    Say(Tr("Save the recovery key first, and say so above."), /*warning=*/true);
  }
}

void SyncDialog::Follow() {
  const auto state = setup_.State();
  // Disabling a page takes the focus away from its field.
  if (state.busy && !busy_) focused_ = wxWindow::FindFocus();
  const bool answered = busy_ && !state.busy;
  busy_ = state.busy;
  for (wxWindow* page : std::initializer_list<wxWindow*>{
           code_page_, address_page_, unlock_page_, create_page_}) {
    page->Enable(!busy_);
  }
  next_->Enable(!busy_ &&
                (step_ != SetupStep::kRecovery || recovery_page_->IsSaved()));
  swap_->Enable(!busy_);
  home_->Enable(!busy_);
  cancel_->Enable(state.may_leave);
  if (state.configured && !std::exchange(told_, true)) configured_();
  if (state.step != step_) {
    Enter(state);
  } else if (answered && focused_ != nullptr) {
    focused_->SetFocus();
  }
  if (busy_) {
    Say(wxString::FromUTF8(Tr("Contacting your device…")), /*warning=*/false);
  } else if (!state.error.empty()) {
    Say(Utf(state.error), /*warning=*/true);
  }
}

void SyncDialog::ShowProgress(const sync::AutoStatus& status) {
  // Before that, it is about the previous server.
  if (told_) progress_ = status;
  if (step_ != SetupStep::kDone) return;
  Say(Utf(sync::Describe(status)), status.state == sync::AutoState::kFailed);
}

void SyncDialog::Say(const wxString& text, bool warning) {
  status_->SetForegroundColour(warning ? Colours().warning : Colours().text);
  status_->SetLabel(text);
  status_->Wrap(Px(this, kWidth));
  FitDialog(this);
}

}  // namespace mandua::gui
