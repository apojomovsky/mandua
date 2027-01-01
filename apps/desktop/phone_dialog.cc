#include "desktop/phone_dialog.h"

#include <wx/dcbuffer.h>
#include <wx/sizer.h>

#include <algorithm>
#include <utility>

#include "desktop/device_dialog.h"
#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/recovery_page.h"
#include "desktop/sketch_panel.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"

namespace mandua::gui {
namespace {

using sync::PhoneStep;

constexpr int kWidth = 480;
// Six for each square of the link, with its margin.
constexpr int kDrawing = 270;
// Of the number that the phone shows.
constexpr std::size_t kDigits = 4;

// What each step shows; the code needs all the room.
std::optional<Sketch> SketchOf(const sync::PhoneState& state) {
  switch (state.step) {
    case PhoneStep::kUnlock:
    case PhoneStep::kCreate:
      return Sketch::kLocked;
    case PhoneStep::kNumber:
      return state.kind == sync::Kind::kComputer ? Sketch::kNumberFromComputer
                                                 : Sketch::kNumberFromPhone;
    case PhoneStep::kDone:
      return state.kind == sync::Kind::kComputer ? Sketch::kComputersJoined
                                                 : Sketch::kComputerJoined;
    case PhoneStep::kRecovery:
      return Sketch::kRecoverySheet;
    case PhoneStep::kCode:
      if (state.kind == sync::Kind::kComputer) return Sketch::kCodeFromComputer;
      break;
  }
  return std::nullopt;
}

wxPanel* Page(wxWindow* dialog) {
  auto* page = new wxPanel(dialog);
  page->SetSizer(new wxBoxSizer(wxVERTICAL));
  return page;
}

}  // namespace

wxTextCtrl* PhoneDialog::Field(wxWindow* page, const wxString& label,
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

PhoneDialog::PhoneDialog(wxWindow* parent, const std::filesystem::path& root,
                         std::function<void()> configured, Purpose purpose)
    : wxDialog(parent, wxID_ANY, Tr("Devices")),
      root_(root),
      configured_(std::move(configured)),
      purpose_(purpose),
      connection_(
          root,
          [this] {
            // Called on another thread.
            CallAfter([this] {
              Follow();
            });
          },
          {}, {}, purpose == Purpose::kAnew,
          purpose == Purpose::kComputer ? sync::Kind::kComputer
                                        : sync::Kind::kPhone) {
  told_ = connection_.State().configured;
  MatchTitleBar(this);
  // Controls created below inherit it.
  SetFont(UiFont(10));
  sketch_ = new SketchPanel(this, Sketch::kLocked);
  title_ = new wxStaticText(this, wxID_ANY, "");
  title_->SetFont(UiFont(14, wxFONTWEIGHT_BOLD));
  explanation_ = new wxStaticText(this, wxID_ANY, "");

  unlock_page_ = Page(this);
  secret_ =
      Field(unlock_page_, Tr("Passphrase or recovery key"), wxTE_PASSWORD);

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

  code_page_ = Page(this);
  drawing_ = new wxPanel(code_page_, wxID_ANY, wxDefaultPosition,
                         wxSize(Px(this, kDrawing), Px(this, kDrawing)));
  drawing_->SetMinSize(wxSize(Px(this, kDrawing), Px(this, kDrawing)));
  drawing_->SetBackgroundStyle(wxBG_STYLE_PAINT);
  NameIt(drawing_, Tr("QR code"));
  drawing_->Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    PaintCode();
  });
  code_page_->GetSizer()->Add(drawing_, 0, wxALIGN_CENTRE | wxBOTTOM,
                              Px(this, 14));
  typed_ = new wxStaticText(code_page_, wxID_ANY, "");
  wxFont large = UiFont(15);
  large.SetFaceName("JetBrains Mono");
  typed_->SetFont(large);
  code_page_->GetSizer()->Add(typed_, 0, wxALIGN_CENTRE | wxBOTTOM,
                              Px(this, 14));

  number_page_ = Page(this);
  number_ = Field(number_page_, Tr("Number"), wxTE_CENTRE);
  number_->SetFont(large);
  number_->SetMaxLength(kDigits);
  // It goes on by itself once it is whole.
  number_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    if (number_->GetValue().length() == kDigits) Next();
  });

  status_ = new wxStaticText(this, wxID_ANY, "");
  swap_ = new wxButton(this, wxID_ANY, Tr("Type It Instead"));
  swap_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (purpose_ == Purpose::kComputer) {
      // That one reaches further, and lasts longer.
      DeviceDialog(this, root_).ShowModal();
      return;
    }
    connection_.Renew(/*typing=*/!typing_);
    Follow();
  });
  cancel_ = new wxButton(this, wxID_CANCEL, Tr("Cancel"));
  cancel_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Leave();
  });
  next_ = new wxButton(this, wxID_OK, Tr("Continue"));
  next_->SetDefault();
  next_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Next();
  });
  Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& event) {
    if (!connection_.State().may_leave && event.CanVeto()) event.Veto();
    Leave();
  });

  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(swap_);
  buttons->AddStretchSpacer(1);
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
           unlock_page_, create_page_, recovery_page_, code_page_,
           number_page_}) {
    sizer->Add(page, 0, wxEXPAND | side, Px(this, 24));
  }
  sizer->Add(status_, 0, wxEXPAND | side, Px(this, 24));
  sizer->Add(buttons, 0, wxEXPAND | wxALL, Px(this, 24));
  SetSizer(sizer);
  sizer->SetMinSize(Px(this, kWidth + 48), -1);
  Follow();
  CentreOnParent();
}

// Dark on light whatever the theme, as some cameras do not read the reverse.
void PhoneDialog::PaintCode() {
  wxAutoBufferedPaintDC dc(drawing_);
  dc.SetBackground(*wxWHITE_BRUSH);
  dc.Clear();
  if (!picture_) return;
  const auto area = drawing_->GetClientSize();
  const int squares = picture_->Size() + 2 * kQrMargin;
  const int side = std::max(1, std::min(area.x, area.y) / squares);
  const int left = (area.x - side * picture_->Size()) / 2;
  const int top = (area.y - side * picture_->Size()) / 2;
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(*wxBLACK_BRUSH);
  for (int y = 0; y < picture_->Size(); ++y) {
    for (int x = 0; x < picture_->Size(); ++x) {
      if (picture_->IsDark(x, y)) {
        dc.DrawRectangle(left + x * side, top + y * side, side, side);
      }
    }
  }
}

void PhoneDialog::Enter(const sync::PhoneState& state) {
  step_ = state.step;
  link_ = state.link;
  typing_ = state.typing;
  const bool code = state.step == PhoneStep::kCode;
  const auto told = sync::TextOf(state);
  if (const auto sketch = SketchOf(state)) sketch_->SetSketch(*sketch);
  sketch_->Show(SketchOf(state).has_value());
  title_->SetLabel(Utf(told.title));
  explanation_->SetLabel(Utf(told.explanation));
  explanation_->Wrap(Px(this, kWidth));
  unlock_page_->Show(state.step == PhoneStep::kUnlock);
  create_page_->Show(state.step == PhoneStep::kCreate);
  recovery_page_->Show(state.step == PhoneStep::kRecovery);
  recovery_page_->SetKey(Utf(state.recovery_key));
  code_page_->Show(code && !link_.empty());
  number_page_->Show(state.step == PhoneStep::kNumber);
  number_->Clear();
  tried_.clear();
  picture_.reset();
  if (!link_.empty()) picture_.emplace(link_);
  drawing_->Show(!typing_);
  drawing_->Refresh();
  // Three groups in each line, which are easier to follow.
  auto text = state.code;
  for (std::size_t at = 17; at < text.size(); at += 18) text[at] = '\n';
  typed_->SetLabel(Utf(text));
  typed_->Show(typing_);
  // Without a network there is still the long code for another computer.
  swap_->Show(code && (!link_.empty() || purpose_ == Purpose::kComputer));
  swap_->SetLabel(
      purpose_ == Purpose::kComputer
          ? Tr("Not on the Same Wi-Fi?")
          : (typing_ ? Tr("Scan It Instead") : Tr("Type It Instead")));
  const bool done = state.step == PhoneStep::kDone;
  cancel_->Show(state.step != PhoneStep::kRecovery && !done);
  next_->Show(state.step != PhoneStep::kRecovery && (!code || link_.empty()));
  next_->SetLabel(
      code ? Tr("New Code")
           : (done ? Tr("Close")
                   : (state.step == PhoneStep::kNumber ? Tr("Connect")
                                                       : Tr("Continue"))));
  wxWindow* first = next_;
  switch (state.step) {
    case PhoneStep::kUnlock:
      first = secret_;
      break;
    case PhoneStep::kCreate:
      first = passphrase_;
      break;
    case PhoneStep::kRecovery:
      first = recovery_page_;
      break;
    case PhoneStep::kNumber:
      first = number_;
      break;
    case PhoneStep::kCode:
      if (!link_.empty()) first = cancel_;
      break;
    case PhoneStep::kDone:
      break;
  }
  first->SetFocus();
}

void PhoneDialog::Next() {
  const auto state = connection_.State();
  if (state.busy) return;
  switch (state.step) {
    case PhoneStep::kUnlock:
      connection_.Unlock(secret_->GetValue().utf8_string());
      break;
    case PhoneStep::kCreate:
      connection_.Create(passphrase_->GetValue().utf8_string());
      break;
    case PhoneStep::kRecovery:
      connection_.ConfirmSaved();
      break;
    case PhoneStep::kCode:
      connection_.Renew(typing_);
      break;
    case PhoneStep::kNumber:
      // Pressing Enter too is not another try.
      if (const auto number = number_->GetValue(); number != tried_) {
        tried_ = number;
        connection_.Enter(number.utf8_string());
      }
      break;
    case PhoneStep::kDone:
      return Leave();
  }
  Follow();
}

void PhoneDialog::Leave() {
  const auto state = connection_.State();
  if (state.may_leave) {
    EndModal(state.step == PhoneStep::kDone ? wxID_OK : wxID_CANCEL);
  } else if (!state.busy) {
    Say(Tr("Save the recovery sheet first."), /*warning=*/true);
  }
}

void PhoneDialog::Follow() {
  const auto state = connection_.State();
  if (state.configured && !std::exchange(told_, true)) configured_();
  if (!step_ || state.step != *step_ || state.link != link_ ||
      state.typing != typing_) {
    Enter(state);
  } else if (!state.busy && state.step == PhoneStep::kNumber &&
             !state.error.empty()) {
    number_->SetFocus();
    number_->SelectAll();
  }
  next_->Enable(!state.busy);
  // GTK forgets it while it is disabled.
  if (next_->IsShown() && next_->IsEnabled()) next_->SetDefault();
  swap_->Enable(!state.busy);
  cancel_->Enable(state.may_leave);
  Say(state.busy ? wxString(Tr("One moment…")) : Utf(state.error),
      /*warning=*/!state.busy);
}

void PhoneDialog::Say(const wxString& text, bool warning) {
  status_->SetForegroundColour(warning ? Colours().warning : Colours().text);
  status_->SetLabel(text);
  status_->Wrap(Px(this, kWidth));
  FitDialog(this);
}

}  // namespace mandua::gui
