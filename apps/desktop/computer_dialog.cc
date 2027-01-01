#include "desktop/computer_dialog.h"

#include <wx/sizer.h>

#include <utility>

#include "mandua/places.h"

#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/sketch_panel.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"

namespace mandua::gui {
namespace {

using sync::ComputerStep;

constexpr int kWidth = 480;

Sketch SketchOf(ComputerStep step) {
  switch (step) {
    case ComputerStep::kNumber:
      return Sketch::kNumberFromComputer;
    case ComputerStep::kSend:
    case ComputerStep::kTaken:
      return Sketch::kComputerSendsNotes;
    case ComputerStep::kCode:
    case ComputerStep::kConfirm:
    case ComputerStep::kDone:
      break;
  }
  return Sketch::kCodeFromComputer;
}

}  // namespace

ComputerDialog::ComputerDialog(wxWindow* parent,
                               const std::filesystem::path& root,
                               const std::string& code,
                               std::function<void()> configured)
    : wxDialog(parent, wxID_ANY, Tr("Devices")),
      configured_(std::move(configured)),
      connection_(
          root,
          [this] {
            // Called on another thread.
            CallAfter([this] {
              Follow();
            });
          },
          /*itself=*/false, sync::Kind::kComputer) {
  MatchTitleBar(this);
  // Controls created below inherit it.
  SetFont(UiFont(10));
  sketch_ = new SketchPanel(this, Sketch::kCodeFromComputer);
  title_ = new wxStaticText(this, wxID_ANY, "");
  title_->SetFont(UiFont(14, wxFONTWEIGHT_BOLD));
  explanation_ = new wxStaticText(this, wxID_ANY, "");
  number_ = new wxStaticText(this, wxID_ANY, "");
  wxFont large = UiFont(30);
  large.SetFaceName("JetBrains Mono");
  number_->SetFont(large);
  status_ = new wxStaticText(this, wxID_ANY, "");
  cancel_ = new wxButton(this, wxID_CANCEL, Tr("Cancel"));
  cancel_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Leave();
  });
  next_ = new wxButton(this, wxID_OK, Tr("Send My Notes"));
  next_->SetDefault();
  next_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Next();
  });
  Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) {
    Leave();
  });

  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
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
  sizer->Add(number_, 0, wxALIGN_CENTRE | wxBOTTOM, Px(this, 14));
  sizer->Add(status_, 0, wxEXPAND | side, Px(this, 24));
  sizer->Add(buttons, 0, wxEXPAND | wxALL, Px(this, 24));
  SetSizer(sizer);
  sizer->SetMinSize(Px(this, kWidth + 48), -1);

  connection_.Take(code);
  if (connection_.State().step == ComputerStep::kConfirm) Next();
  Follow();
  CentreOnParent();
}

void ComputerDialog::Next() {
  const auto state = connection_.State();
  if (state.busy) return;
  if (state.step == ComputerStep::kDone) return Leave();
  // It was used up, or nothing answered there.
  if (!state.error.empty()) return EndModal(wxID_RETRY);
  connection_.Confirm(CurrentPlaces().device_name);
  Follow();
}

void ComputerDialog::Leave() {
  EndModal(connection_.State().step == ComputerStep::kDone ? wxID_OK
                                                           : wxID_CANCEL);
}

void ComputerDialog::Follow() {
  const auto state = connection_.State();
  const bool failed = !state.busy && !state.error.empty();
  const bool done = state.step == ComputerStep::kDone;
  const bool asks =
      state.step == ComputerStep::kSend || state.step == ComputerStep::kTaken;
  if (state.configured && done && !std::exchange(told_, true)) configured_();
  const bool entered = !step_ || *step_ != state.step;
  step_ = state.step;
  const auto told = sync::TextOf(state);
  sketch_->SetSketch(done ? Sketch::kComputersJoined : SketchOf(state.step));
  title_->SetLabel(Utf(told.title));
  explanation_->SetLabel(Utf(told.explanation));
  explanation_->Wrap(Px(this, kWidth));
  number_->SetLabel(Utf(state.number));
  number_->Show(!state.number.empty());
  cancel_->Show(!done);
  next_->Show(done || failed || (asks && !state.busy));
  next_->SetLabel(done                                 ? Tr("Close")
                  : failed                             ? Tr("Type Another Code")
                  : state.step == ComputerStep::kTaken ? Tr("Use That One")
                                                       : Tr("Send My Notes"));
  if (entered || failed) {
    // What sends the notes is not done by somebody who only pressed Enter.
    wxWindow* first = (done || failed) ? next_ : cancel_;
    first->SetFocus();
  }
  status_->SetForegroundColour(failed ? Colours().warning : Colours().text);
  status_->SetLabel(failed ? Utf(state.error)
                    : state.step == ComputerStep::kNumber
                        ? wxString(Tr("Waiting..."))
                    : state.busy ? wxString(Tr("One moment…"))
                                 : wxString());
  status_->Wrap(Px(this, kWidth));
  FitDialog(this);
}

}  // namespace mandua::gui
