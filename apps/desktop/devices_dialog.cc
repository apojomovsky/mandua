#include "desktop/devices_dialog.h"

#include <wx/display.h>
#include <wx/sizer.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include "mandua/sync/away.h"
#include "mandua/sync/home_server.h"
#include "mandua/sync/server_setup.h"

#include "desktop/away_dialog.h"
#include "desktop/language.h"
#include "desktop/main_frame.h"
#include "desktop/names.h"
#include "desktop/question.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"

namespace mandua::gui {
namespace {

constexpr int kWidth = 560;
// How much of the screen it may take before the list scrolls.
constexpr double kTallest = 0.85;

}  // namespace

DevicesDialog::DevicesDialog(wxWindow* parent,
                             const std::filesystem::path& root)
    : wxDialog(parent, wxID_ANY, Tr("Devices")),
      root_(root),
      list_(root, [this] {
        // Called on another thread.
        CallAfter([this] {
          Follow();
        });
      }) {
  MatchTitleBar(this);
  // Controls created below inherit it.
  SetFont(UiFont(10));
  auto* help = new wxStaticText(this, wxID_ANY, Tr(sync::kDevicesHelp));
  help->Wrap(Px(this, kWidth));
  rows_ = new DeviceRows(
      this,
      [this](const sync::Device& device) {
        Rename(device);
      },
      [this](const sync::Device& device) {
        Remove(device);
      });
  dot_ = new wxStaticText(this, wxID_ANY, wxString(wxUniChar(0x25CF)));
  status_ = new wxStaticText(this, wxID_ANY, "");
  away_ = new wxStaticText(this, wxID_ANY, "");
  change_ = new wxButton(this, wxID_ANY, Tr("Change..."));
  NameIt(change_, Tr("Away from home"));
  change_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    ChangeAway();
  });
  const auto adds = [this](const wxString& name, DevicesChoice choice) {
    auto* button = new wxButton(this, wxID_ANY, name);
    button->Bind(wxEVT_BUTTON, [this, choice](wxCommandEvent&) {
      Choose(choice);
    });
    return button;
  };
  phone_ = adds(Tr("Add a Phone"), DevicesChoice::kPhone);
  computer_ = adds(Tr("Add a Computer"), DevicesChoice::kComputer);
  auto* close = new wxButton(this, wxID_CANCEL, Tr("Close"));
  rows_->Bind(wxEVT_CHAR, [this](wxKeyEvent& event) {
    switch (event.GetKeyCode()) {
      case 'a':
        return Choose(DevicesChoice::kPhone);
      case 'c':
        return Choose(DevicesChoice::kComputer);
      case 'u':
        if (update_->IsShown()) Choose(DevicesChoice::kUpdate);
        return;
      case 'w':
        return ChangeAway();
      case 'q':
        return EndModal(wxID_CANCEL);
      default:
        event.Skip();
    }
  });

  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(phone_, 0, wxRIGHT, Px(this, 8));
  buttons->Add(computer_);
  buttons->AddStretchSpacer(1);
  buttons->Add(close);
  auto* state = new wxBoxSizer(wxHORIZONTAL);
  state->Add(dot_, 0, wxRIGHT, Px(this, 8));
  state->Add(status_, 1);
  auto* column = new wxBoxSizer(wxVERTICAL);
  column->SetMinSize(Px(this, kWidth), -1);
  column->Add(help, 0, wxBOTTOM, Px(this, 14));
  column->Add(rows_, 0, wxEXPAND | wxBOTTOM, Px(this, 14));
  column->Add(state, 0, wxEXPAND | wxBOTTOM, Px(this, 20));
  auto* news = new wxBoxSizer(wxHORIZONTAL);
  notice_ = new wxStaticText(this, wxID_ANY, Tr(sync::kUpdateNotice));
  update_ = adds(Tr("Update It"), DevicesChoice::kUpdate);
  news->Add(notice_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, Px(this, 8));
  news->Add(update_, 0, wxALIGN_CENTRE_VERTICAL);
  column->Add(news, 0, wxEXPAND | wxBOTTOM, Px(this, 8));
  if (sync::SharesItself(root)) {
    auto* depends = new wxBoxSizer(wxHORIZONTAL);
    depends->Add(
        new wxStaticText(this, wxID_ANY, Tr("Works while this computer is on")),
        1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, Px(this, 8));
    depends->Add(adds(Tr("Add an Always-On Device"), DevicesChoice::kAlwaysOn),
                 0, wxALIGN_CENTRE_VERTICAL);
    column->Add(depends, 0, wxEXPAND | wxBOTTOM, Px(this, 8));
  }
  auto* away = new wxBoxSizer(wxHORIZONTAL);
  away->Add(away_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, Px(this, 8));
  away->Add(change_, 0, wxALIGN_CENTRE_VERTICAL);
  column->Add(away, 0, wxEXPAND | wxBOTTOM, Px(this, 20));
  column->Add(buttons, 0, wxEXPAND);
  auto* margin = new wxBoxSizer(wxVERTICAL);
  margin->Add(column, 1, wxEXPAND | wxALL, Px(this, 24));
  SetSizer(margin);
  Follow();
  rows_->SetFocus();
}

void DevicesDialog::Choose(DevicesChoice choice) {
  chosen_ = choice;
  EndModal(wxID_OK);
}

DevicesChoice DevicesDialog::ShowThem() {
  return ShowModal() == wxID_OK ? chosen_ : DevicesChoice::kNothing;
}

void DevicesDialog::Follow() {
  const auto state = list_.State();
  const auto count = state.devices.size();
  const bool wrong = state.unreachable || !state.error.empty();
  if (state.left) return Choose(DevicesChoice::kLeft);
  if (state.cannot_leave && std::exchange(leaving_, false)) {
    CallAfter([this] {
      AskToLeaveAnyway();
    });
  }
  rows_->Show(state.devices, state.current && !state.busy, !state.busy);
  dot_->SetForegroundColour(state.busy ? Colours().muted
                            : wrong    ? Colours().warning
                                       : Colours().good);
  status_->SetForegroundColour(wrong ? Colours().warning : Colours().muted);
  status_->SetLabel(
      count == 1 && state.current && !state.busy && !wrong
          ? Tr("No other device shares your notes yet.")
          : Utf(sync::DeviceListNote(state, std::chrono::system_clock::now())));
  status_->Wrap(Px(this, kWidth - 20));
  // With nothing else to do here, it is what stands out.
  if (count == 1 && state.current) phone_->SetDefault();

  const bool outdated = state.outdated && sync::ServerSetup::IsPossible();
  notice_->Show(outdated);
  update_->Show(outdated);

  const auto away = sync::AwayChoice(root_).State();
  away_->Show(away.possible);
  change_->Show(away.possible);
  away_->SetLabel(Tr("Away from home: {0}", sync::AwayLabel(away.away)));

  rows_->SetMinSize(wxSize(-1, 0));
  const int rest = GetSizer()->CalcMin().y + Px(this, 48);
  const int most =
      static_cast<int>(wxDisplay(this).GetClientArea().height * kTallest) -
      rest;
  int height = rows_->HeightOf(static_cast<double>(count));
  if (height > most) {
    // Half a row tells that there are more.
    const double shown =
        std::floor(static_cast<double>(most) / rows_->HeightOf(1) - 0.5) + 0.5;
    height = rows_->HeightOf(std::max(shown, 1.5));
  }
  rows_->SetMinSize(wxSize(-1, height));
  FitDialog(this);
  CentreOnParent();
}

void DevicesDialog::ChangeAway() {
  if (!change_->IsShown()) return;
  AwayDialog(this, root_).ShowModal();
  Follow();
}

void DevicesDialog::Rename(const sync::Device& device) {
  const auto name = MainFrame::AskName(this, device.name);
  if (!name) return;
  list_.Rename(device.id, *name);
  Follow();
}

void DevicesDialog::Leave() {
  if (!Question(this, Tr("Disconnect"),
                {Tr(sync::kDepartureQuestion), Utf(sync::DepartureHelp(root_)),
                 Tr("&Disconnect"), Tr("&Cancel")})
           .Ask()) {
    return;
  }
  leaving_ = true;
  list_.Leave(/*anyway=*/false);
  Follow();
}

void DevicesDialog::AskToLeaveAnyway() {
  if (!Question(this, Tr("Disconnect"),
                {Tr(sync::kLeaveAnywayQuestion), Tr(sync::kLeaveAnywayHelp),
                 Tr("&Disconnect Anyway"), Tr("&Cancel")})
           .Ask()) {
    return;
  }
  list_.Leave(/*anyway=*/true);
  Follow();
}

void DevicesDialog::Remove(const sync::Device& device) {
  if (device.ours) return Leave();
  if (!Question(this, Tr("Remove"),
                {Utf(sync::RemovalQuestion(device)), Tr(sync::kRemovalHelp),
                 Tr("&Remove"), Tr("&Cancel")})
           .Ask()) {
    return;
  }
  list_.Remove(device.id);
  Follow();
}

}  // namespace mandua::gui
