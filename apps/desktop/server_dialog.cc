#include "desktop/server_dialog.h"

#include <wx/sizer.h>

#include <initializer_list>

#include "desktop/away_dialog.h"
#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/recovery_page.h"
#include "desktop/sketch_panel.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"

namespace mandua::gui {
namespace {

using sync::ServerProblem;
using sync::ServerStep;

constexpr int kWidth = 480;

wxPanel* Page(wxWindow* dialog) {
  auto* page = new wxPanel(dialog);
  page->SetSizer(new wxBoxSizer(wxVERTICAL));
  return page;
}

}  // namespace

wxTextCtrl* ServerDialog::Field(wxWindow* page, const wxString& label,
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

ServerDialog::ServerDialog(wxWindow* parent, const std::filesystem::path& root,
                           sync::ServerSetup& setup)
    : wxDialog(parent, wxID_ANY, Tr("Devices")), root_(root), setup_(setup) {
  MatchTitleBar(this);
  // Controls created below inherit it.
  SetFont(UiFont(10));
  sketch_ = new SketchPanel(this, Sketch::kAlwaysOn);
  title_ = new wxStaticText(this, wxID_ANY, "");
  title_->SetFont(UiFont(14, wxFONTWEIGHT_BOLD));
  explanation_ = new wxStaticText(this, wxID_ANY, "");

  create_page_ = Page(this);
  // It is seen, as it is chosen now and typed only once.
  passphrase_ = Field(create_page_, Tr("Passphrase"), 0);

  recovery_page_ = new RecoveryPage(
      this, root_,
      [this](const wxString& text, bool warning) {
        Say(text, warning);
      },
      [this] {
        Next();
      });

  place_page_ = Page(this);
  host_ = Field(place_page_, Tr("Its name or address"), 0);
  host_->SetHint("192.0.2.50");
  user_ = Field(place_page_, Tr("Your user there"), 0);
  password_ = Field(place_page_, Tr("Password there"), wxTE_PASSWORD);

  lines_ = new wxStaticText(this, wxID_ANY, "");
  status_ = new wxStaticText(this, wxID_ANY, "");
  guide_ = new wxButton(this, wxID_ANY, Tr("What Do I Need?"));
  guide_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    ShowPage(this, root_, Tr("What you need"), sync::ServerGuide());
  });
  code_ = new wxButton(this, wxID_ANY, Tr("I Have a Code"));
  code_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    EndModal(wxID_RETRY);
  });
  anew_ = new wxButton(this, wxID_ANY, Tr("It Was Installed Anew"));
  anew_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Install(/*anew=*/true);
  });
  cancel_ = new wxButton(this, wxID_ANY, Tr("Cancel"));
  cancel_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (setup_.State().step != ServerStep::kWorking) return Leave();
    setup_.Cancel();
    cancel_->Disable();
  });
  next_ = new wxButton(this, wxID_OK, Tr("Continue"));
  next_->SetDefault();
  next_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Next();
  });
  Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& event) {
    if (!setup_.State().may_leave && event.CanVeto()) event.Veto();
    Leave();
  });
  Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& event) {
    if (event.GetKeyCode() != WXK_ESCAPE) return event.Skip();
    Leave();
  });

  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(guide_);
  buttons->AddStretchSpacer(1);
  buttons->Add(code_, 0, wxRIGHT, Px(this, 8));
  buttons->Add(anew_, 0, wxRIGHT, Px(this, 8));
  buttons->Add(cancel_, 0, wxRIGHT, Px(this, 8));
  buttons->Add(next_);
  const int side = wxLEFT | wxRIGHT;
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->AddSpacer(Px(this, 24));
  sizer->Add(sketch_, 0, wxEXPAND | side, Px(this, 24));
  sizer->AddSpacer(Px(this, 12));
  sizer->Add(title_, 0, side, Px(this, 24));
  sizer->AddSpacer(Px(this, 10));
  sizer->Add(explanation_, 0, side, Px(this, 24));
  sizer->AddSpacer(Px(this, 16));
  for (wxWindow* page : std::initializer_list<wxWindow*>{
           create_page_, recovery_page_, place_page_, lines_}) {
    sizer->Add(page, 0, wxEXPAND | side, Px(this, 24));
  }
  sizer->Add(status_, 0, wxEXPAND | side, Px(this, 24));
  sizer->Add(buttons, 0, wxEXPAND | wxALL, Px(this, 24));
  SetSizer(sizer);
  sizer->SetMinSize(Px(this, kWidth + 48), -1);
  host_->SetValue(Utf(setup_.State().host));
  user_->SetValue(Utf(setup_.State().user));
  Follow();
  CentreOnParent();
}

void ServerDialog::Enter(const sync::ServerSetupState& state) {
  // Setting it up and failing leads back to what was typed.
  const bool again = step_ == ServerStep::kWorking;
  step_ = state.step;
  const auto told = sync::TextOf(state);
  const bool secret = state.step == ServerStep::kCreate;
  const bool recovery = state.step == ServerStep::kRecovery;
  sketch_->SetSketch(secret     ? Sketch::kLocked
                     : recovery ? Sketch::kRecoverySheet
                                : Sketch::kAlwaysOn);
  title_->SetLabel(Utf(told.title));
  explanation_->SetLabel(Utf(told.explanation));
  explanation_->Wrap(Px(this, kWidth));
  create_page_->Show(secret);
  recovery_page_->Show(recovery);
  recovery_page_->SetKey(Utf(state.recovery_key));
  place_page_->Show(state.step == ServerStep::kPlace);
  lines_->Show(state.step == ServerStep::kWorking);
  guide_->Show(state.step == ServerStep::kPlace);
  const bool done = state.step == ServerStep::kDone;
  cancel_->Show(!recovery && !done);
  next_->Show(!recovery);
  next_->SetLabel(done || state.step == ServerStep::kWorking ? Tr("Close")
                  : state.updating                           ? Tr("Update It")
                  : state.step == ServerStep::kPlace         ? Tr("Set It Up")
                                                             : Tr("Continue"));
  wxWindow* first = next_;
  switch (state.step) {
    case ServerStep::kCreate:
      first = passphrase_;
      break;
    case ServerStep::kRecovery:
      first = recovery_page_;
      break;
    case ServerStep::kPlace:
      first = again && state.problem == ServerProblem::kNotLetIn ? password_
              : !state.updating                                  ? host_
              : state.user.empty()                               ? user_
                                                                 : password_;
      break;
    case ServerStep::kWorking:
    case ServerStep::kDone:
      break;
  }
  first->SetFocus();
  if (first == password_) password_->SelectAll();
}

void ServerDialog::Next() {
  const auto state = setup_.State();
  if (state.busy && state.step != ServerStep::kWorking) return;
  switch (state.step) {
    case ServerStep::kCreate:
      setup_.Create(passphrase_->GetValue().utf8_string());
      break;
    case ServerStep::kRecovery:
      setup_.ConfirmSaved();
      break;
    case ServerStep::kPlace:
      return Install(/*anew=*/false);
    case ServerStep::kWorking:
    case ServerStep::kDone:
      return Leave();
  }
  Follow();
}

void ServerDialog::Install(bool anew) {
  setup_.Install({host_->GetValue().utf8_string(),
                  user_->GetValue().utf8_string(),
                  password_->GetValue().utf8_string(), anew});
  Follow();
}

void ServerDialog::Leave() {
  const auto state = setup_.State();
  if (state.may_leave) {
    EndModal(state.step == ServerStep::kDone ? wxID_OK : wxID_CANCEL);
  } else if (!state.busy) {
    Say(Tr("Save the recovery sheet first."), /*warning=*/true);
  }
}

void ServerDialog::Follow() {
  const auto state = setup_.State();
  if (state.step != step_) Enter(state);
  const bool working = state.step == ServerStep::kWorking;
  // There is one already, so there is nothing to fill in.
  const bool useless = state.problem == ServerProblem::kHasOne;
  place_page_->Enable(!useless);
  next_->Enable(working || (!state.busy && !useless));
  // GTK forgets it while it is disabled.
  if (next_->IsEnabled()) next_->SetDefault();
  cancel_->Enable(state.may_leave);
  code_->Show(state.problem == ServerProblem::kTaken);
  const bool other_key = state.problem == ServerProblem::kOtherKey;
  anew_->Show(other_key);
  // There is no room for both, and it is no help with that.
  guide_->Show(state.step == ServerStep::kPlace && !other_key);
  wxString lines;
  const auto all = sync::LinesOf(state);
  for (std::size_t i = 0; i < all.size(); ++i) {
    const bool finished = i + 1 < all.size();
    lines += wxString::FromUTF8(finished ? "✓  " : "●  ") + Utf(all[i]) +
             (finished ? "\n" : "");
  }
  lines_->SetLabel(lines);
  Say(state.busy && !working ? wxString(Tr("One moment…")) : Utf(state.error),
      /*warning=*/!state.busy);
}

void ServerDialog::Say(const wxString& text, bool warning) {
  status_->SetForegroundColour(warning ? Colours().warning : Colours().text);
  status_->SetLabel(text);
  status_->Wrap(Px(this, kWidth));
  FitDialog(this);
}

}  // namespace mandua::gui
