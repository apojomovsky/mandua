#include "gui/sync_dialog.h"

#include <wx/clipbrd.h>
#include <wx/sizer.h>

#include <exception>
#include <utility>

#include "gui/theme.h"
#include "mandua/sync/http.h"
#include "mandua/sync/vault.h"

namespace mandua::gui {
namespace {

constexpr int kWidth = 460;

std::string Trimmed(const wxTextCtrl& field) {
  return field.GetValue().Strip(wxString::both).utf8_string();
}

wxStaticText* Explain(wxWindow* page, const wxString& text) {
  auto* label = new wxStaticText(page, wxID_ANY, text);
  label->Wrap(Px(page, kWidth));
  page->GetSizer()->Add(label, 0, wxBOTTOM, Px(page, 14));
  return label;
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
  field->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) {
    Next();
  });
  page->GetSizer()->Add(field, 0, wxEXPAND | wxBOTTOM, Px(page, 14));
  return field;
}

SyncDialog::SyncDialog(wxWindow* parent, std::filesystem::path root)
    : wxDialog(parent, wxID_ANY, "Set Up Sync"), root_(std::move(root)) {
  // Controls created below inherit it.
  SetFont(UiFont(10));
  server_page_ = Page(this);
  Explain(server_page_,
          "Keep these notes on your own server. They are encrypted before "
          "they leave this computer.");
  url_ = Field(server_page_, "Connection code or server address");
  url_->SetHint("https://notes.example.org");
  token_ =
      Field(server_page_, "Server token, if there is no code", wxTE_PASSWORD);
  allow_http_ = new wxCheckBox(
      server_page_, wxID_ANY, "Allow unencrypted HTTP (trusted networks only)");
  server_page_->GetSizer()->Add(allow_http_, 0, wxBOTTOM, Px(this, 14));

  unlock_page_ = Page(this);
  Explain(unlock_page_,
          "This server already holds a vault. Unlock it to add this device.");
  secret_ = Field(unlock_page_, "Passphrase or recovery key", wxTE_PASSWORD);

  create_page_ = Page(this);
  Explain(create_page_,
          "This server is new. Choose the passphrase that encrypts your "
          "notes; the server never learns it.");
  passphrase_ = Field(create_page_, "Passphrase", wxTE_PASSWORD);
  repeated_ = Field(create_page_, "Repeat the passphrase", wxTE_PASSWORD);

  recovery_page_ = Page(this);
  Explain(recovery_page_,
          "Sync is set up. This recovery key unlocks your notes if you forget "
          "the passphrase. It is shown only now; keep it somewhere safe.");
  recovery_ =
      new wxTextCtrl(recovery_page_, wxID_ANY, "", wxDefaultPosition,
                     wxSize(-1, Px(this, 60)), wxTE_READONLY | wxTE_MULTILINE);
  recovery_page_->GetSizer()->Add(recovery_, 0, wxEXPAND | wxBOTTOM,
                                  Px(this, 8));
  auto* copy = new wxButton(recovery_page_, wxID_ANY, "Copy");
  copy->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (wxTheClipboard->Open()) {
      wxTheClipboard->SetData(new wxTextDataObject(recovery_->GetValue()));
      wxTheClipboard->Close();
      status_->SetLabel("Recovery key copied");
    }
  });
  recovery_page_->GetSizer()->Add(copy, 0, wxBOTTOM, Px(this, 14));
  saved_ = new wxCheckBox(recovery_page_, wxID_ANY, "I saved the recovery key");
  saved_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
    next_->Enable(saved_->GetValue());
  });
  recovery_page_->GetSizer()->Add(saved_, 0, wxBOTTOM, Px(this, 14));

  status_ = new wxStaticText(this, wxID_ANY, "");
  cancel_ = new wxButton(this, wxID_CANCEL, "Cancel");
  next_ = new wxButton(this, wxID_OK, "Continue");
  next_->SetDefault();
  next_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Next();
  });
  cancel_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (MayClose()) EndModal(wxID_CANCEL);
  });
  Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& event) {
    if (!MayClose() && event.CanVeto()) return event.Veto();
    EndModal(wxID_CANCEL);
  });

  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->AddStretchSpacer(1);
  buttons->Add(cancel_, 0, wxRIGHT, Px(this, 8));
  buttons->Add(next_);
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  for (auto* page :
       {server_page_, unlock_page_, create_page_, recovery_page_}) {
    sizer->Add(page, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, Px(this, 24));
  }
  sizer->Add(status_, 0, wxEXPAND | wxLEFT | wxRIGHT, Px(this, 24));
  sizer->Add(buttons, 0, wxEXPAND | wxALL, Px(this, 24));
  SetSizer(sizer);

  try {
    const auto existing = sync::LoadConfig(root_);
    // The secrets of a code cannot be typed in these fields.
    if (existing && existing->server.fingerprint.empty()) {
      url_->SetValue(wxString::FromUTF8(existing->server.url.c_str()));
      token_->SetValue(wxString::FromUTF8(existing->server.token.c_str()));
      allow_http_->SetValue(existing->server.allow_http);
    }
  } catch (const std::exception& error) {
    Fail(wxString::FromUTF8(error.what()));
  }
  Go(Step::kServer);
  CentreOnParent();
}

SyncDialog::~SyncDialog() {
  if (remote_) remote_->Cancel();
  if (worker_.joinable()) worker_.join();
}

void SyncDialog::Go(Step step) {
  step_ = step;
  server_page_->Show(step == Step::kServer);
  unlock_page_->Show(step == Step::kUnlock);
  create_page_->Show(step == Step::kCreate);
  recovery_page_->Show(step == Step::kRecovery);
  cancel_->Show(step != Step::kRecovery);
  next_->SetLabel(step == Step::kServer   ? "Continue"
                  : step == Step::kUnlock ? "Connect"
                  : step == Step::kCreate ? "Create Vault"
                                          : "Done");
  next_->Enable(step != Step::kRecovery);
  status_->SetLabel("");
  SetMinSize(wxSize(Px(this, kWidth + 48), -1));
  Layout();
  Fit();
  wxWindow* first = step == Step::kServer   ? static_cast<wxWindow*>(url_)
                    : step == Step::kUnlock ? static_cast<wxWindow*>(secret_)
                    : step == Step::kCreate
                        ? static_cast<wxWindow*>(passphrase_)
                        : static_cast<wxWindow*>(saved_);
  first->SetFocus();
}

void SyncDialog::Next() {
  if (busy_) return;
  try {
    switch (step_) {
      case Step::kServer:
        return Connect();
      case Step::kUnlock:
        return Unlock();
      case Step::kCreate:
        return Create();
      case Step::kRecovery:
        if (saved_->GetValue()) EndModal(wxID_OK);
    }
  } catch (const std::exception& error) {
    Fail(wxString::FromUTF8(error.what()));
  }
}

void SyncDialog::Connect() {
  const auto address = Trimmed(*url_);
  if (sync::LooksLikeCode(address)) {
    config_.server = sync::ParseConnectionCode(address);
  } else {
    config_.server = {address, Trimmed(*token_), allow_http_->GetValue()};
  }
  remote_ = sync::Connect(config_.server);
  auto exists = std::make_shared<bool>();
  Background(
      [this, exists] {
        *exists = remote_->Vault().has_value();
      },
      [this, exists] {
        Go(*exists ? Step::kUnlock : Step::kCreate);
      },
      /*cancellable=*/true);
}

void SyncDialog::Unlock() {
  auto key = std::make_shared<sync::VaultKey>();
  const auto secret = secret_->GetValue().utf8_string();
  Background(
      [this, key, secret] {
        *key = sync::UnlockVault(*remote_, secret);
      },
      [this, key] {
        Save(*key);
        EndModal(wxID_OK);
      },
      /*cancellable=*/true);
}

void SyncDialog::Create() {
  if (passphrase_->GetValue() != repeated_->GetValue()) {
    return Fail("The passphrases differ");
  }
  auto created = std::make_shared<sync::NewVault>();
  const auto passphrase = passphrase_->GetValue().utf8_string();
  // Abandoning it halfway would lose the recovery key of a created vault.
  Background(
      [this, created, passphrase] {
        *created = sync::CreateVault(*remote_, passphrase);
      },
      [this, created] {
        // Shown before saving, so that a failure to save cannot lose it.
        recovery_->SetValue(wxString::FromUTF8(created->recovery_key.c_str()));
        Go(Step::kRecovery);
        Save(created->key);
      },
      /*cancellable=*/false);
}

void SyncDialog::Save(const sync::VaultKey& key) {
  config_.key = key;
  sync::SaveConfig(root_, config_);
  configured_ = true;
}

void SyncDialog::Background(std::function<void()> work,
                            std::function<void()> done, bool cancellable) {
  if (worker_.joinable()) worker_.join();
  Busy(true, cancellable);
  worker_ = std::thread([this, work = std::move(work), done = std::move(done)] {
    std::string error;
    try {
      work();
    } catch (const std::exception& failure) {
      error = failure.what();
    }
    CallAfter([this, done, error] {
      Busy(false);
      if (!error.empty()) return Fail(wxString::FromUTF8(error.c_str()));
      try {
        done();
      } catch (const std::exception& failure) {
        Fail(wxString::FromUTF8(failure.what()));
      }
    });
  });
}

void SyncDialog::Busy(bool busy, bool cancellable) {
  busy_ = busy;
  cancellable_ = cancellable;
  // Disabling a page takes the focus away from its field.
  if (busy) focused_ = wxWindow::FindFocus();
  for (auto* page : {server_page_, unlock_page_, create_page_}) {
    page->Enable(!busy);
  }
  next_->Enable(!busy);
  cancel_->Enable(!busy || cancellable);
  if (busy) {
    status_->SetForegroundColour(wxNullColour);
    status_->SetLabel(wxString::FromUTF8("Contacting the server\xe2\x80\xa6"));
    Layout();
  } else {
    status_->SetLabel("");
    if (focused_) focused_->SetFocus();
  }
}

void SyncDialog::Fail(const wxString& reason) {
  status_->SetForegroundColour(Colours().warning);
  status_->SetLabel(reason);
  status_->Wrap(Px(this, kWidth));
  Layout();
  Fit();
}

bool SyncDialog::MayClose() const {
  if (busy_) return cancellable_;
  return step_ != Step::kRecovery || saved_->GetValue();
}

}  // namespace mandua::gui
