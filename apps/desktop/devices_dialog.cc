#include "desktop/devices_dialog.h"

#include <wx/sizer.h>

#include <algorithm>
#include <chrono>

#include "desktop/language.h"
#include "desktop/main_frame.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"

namespace mandua::gui {
namespace {

constexpr int kWidth = 480;
// Beyond this the list scrolls.
constexpr int kTallest = 320;

}  // namespace

DevicesDialog::DevicesDialog(wxWindow* parent,
                             const std::filesystem::path& root)
    : wxDialog(parent, wxID_ANY, Tr("Devices")), list_(root, [this] {
        // Called on another thread.
        CallAfter([this] {
          Follow();
        });
      }) {
  MatchTitleBar(this);
  // Controls created below inherit it.
  SetFont(UiFont(10));
  auto* title = new wxStaticText(this, wxID_ANY, Tr("Devices"));
  title->SetFont(UiFont(14, wxFONTWEIGHT_BOLD));
  auto* help = new wxStaticText(this, wxID_ANY, Tr(sync::kDevicesHelp));
  help->Wrap(Px(this, kWidth));
  rows_ = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                               wxVSCROLL | wxTAB_TRAVERSAL);
  rows_->SetScrollRate(0, Px(this, 12));
  rows_->SetSizer(new wxBoxSizer(wxVERTICAL));
  status_ = new wxStaticText(this, wxID_ANY, "");

  auto* add = new wxButton(this, wxID_ANY, Tr("Add Another Device..."));
  add->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    EndModal(wxID_ADD);
  });
  close_ = new wxButton(this, wxID_CANCEL, Tr("Close"));
  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(add);
  buttons->AddStretchSpacer(1);
  buttons->Add(close_);
  auto* column = new wxBoxSizer(wxVERTICAL);
  column->Add(title, 0, wxBOTTOM, Px(this, 10));
  column->Add(help, 0, wxBOTTOM, Px(this, 16));
  column->Add(rows_, 1, wxEXPAND | wxBOTTOM, Px(this, 8));
  column->Add(status_, 0, wxEXPAND | wxBOTTOM, Px(this, 16));
  column->Add(buttons, 0, wxEXPAND);
  auto* margin = new wxBoxSizer(wxVERTICAL);
  margin->Add(column, 1, wxEXPAND | wxALL, Px(this, 24));
  SetSizer(margin);
  SetMinSize(wxSize(Px(this, kWidth + 48), -1));
  Follow();
  CentreOnParent();
  close_->SetDefault();
  close_->SetFocus();
}

void DevicesDialog::Follow() {
  const auto state = list_.State();
  // The buttons go away, and without the keyboard not even Esc would work.
  auto* focused = wxWindow::FindFocus();
  if (focused == nullptr || rows_->IsDescendant(focused)) close_->SetFocus();
  rows_->DestroyChildren();
  auto* list = rows_->GetSizer();
  list->Clear();
  const auto now = std::chrono::system_clock::now();
  for (const auto& device : state.devices) {
    auto* name =
        new wxStaticText(rows_, wxID_ANY, Utf(device.name), wxDefaultPosition,
                         wxDefaultSize, wxST_ELLIPSIZE_END);
    name->SetFont(UiFont(10, wxFONTWEIGHT_BOLD));
    auto* seen =
        new wxStaticText(rows_, wxID_ANY, Utf(sync::SeenLabel(device, now)));
    seen->SetForegroundColour(Colours().muted);
    auto* rename = new wxButton(rows_, wxID_ANY, Tr("Rename..."));
    rename->Enable(!state.busy);
    rename->Bind(wxEVT_BUTTON, [this, device](wxCommandEvent&) {
      Rename(device);
    });
    auto* texts = new wxBoxSizer(wxVERTICAL);
    texts->Add(name, 0, wxEXPAND);
    texts->Add(seen, 0, wxTOP, Px(this, 2));
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(texts, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, Px(this, 12));
    row->Add(rename, 0, wxALIGN_CENTRE_VERTICAL);
    list->Add(row, 0, wxEXPAND | wxTOP | wxBOTTOM, Px(this, 6));
  }
  const bool failed = !state.error.empty();
  status_->SetForegroundColour(failed ? Colours().warning : Colours().muted);
  status_->SetLabel(state.busy ? Tr("Contacting your device…")
                               : Utf(state.error));
  status_->Wrap(Px(this, kWidth));
  rows_->FitInside();
  rows_->SetMinSize(
      wxSize(-1, std::min(list->GetMinSize().GetHeight(), Px(this, kTallest))));
  Layout();
  Fit();
}

void DevicesDialog::Rename(const sync::Device& device) {
  const auto name = MainFrame::AskName(this, device.name);
  // Not from within the event of a button that goes away.
  if (name) {
    CallAfter([this, id = device.id, name = *name] {
      list_.Rename(id, name);
      Follow();
    });
  }
}

}  // namespace mandua::gui
