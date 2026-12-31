#include "desktop/find_bar.h"

#include <wx/sizer.h>

#include <utility>

#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/theme.h"

#ifdef __WXMSW__
#include "desktop/controls_windows.h"
#endif

namespace mandua::gui {

FindBar::FindBar(wxWindow* parent, Handlers handlers)
    : wxPanel(parent), handlers_(std::move(handlers)) {
  const int gap = FromDIP(8);
  const auto field = [&](const wxString& hint) {
    auto* text = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                                wxDefaultSize, wxTE_PROCESS_ENTER);
    text->SetHint(hint);
    NameIt(text, hint);
    return text;
  };
  const auto tool = [&](wxSizer* row, Icon icon, const wxString& hint,
                        std::function<void()> action) {
    auto* button = new IconButton(this, icon, hint, std::move(action));
    button->SetGround(&Theme::surface);
    row->Add(button, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, gap / 4);
    tools_.push_back(button);
  };
  const auto button = [&](const wxString& label, bool all) {
    auto* made = new wxButton(this, wxID_ANY, label);
    made->Bind(wxEVT_BUTTON, [this, all](wxCommandEvent&) {
      handlers_.replace(all);
    });
    return made;
  };

  auto* first = new wxBoxSizer(wxHORIZONTAL);
  wanted_ = field(Tr("Find in note"));
  first->Add(wanted_, 1, wxALL, gap);
  tool(first, Icon::kUp, Tr("Previous (Shift+Enter)"), [this] {
    handlers_.find(/*forward=*/false, /*typed=*/false);
  });
  tool(first, Icon::kDown, Tr("Next (Enter)"), [this] {
    handlers_.find(/*forward=*/true, /*typed=*/false);
  });
  tool(first, Icon::kClose, Tr("Close (Esc)"), [this] {
    handlers_.close();
  });

  second_ = new wxBoxSizer(wxHORIZONTAL);
  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  one_ = button(Tr("Replace"), /*all=*/false);
  all_ = button(Tr("Replace All"), /*all=*/true);
  buttons->AddStretchSpacer(1);
  buttons->Add(one_, 0, wxEXPAND | wxRIGHT, gap);
  buttons->Add(all_, 0, wxEXPAND);
  with_ = field(Tr("Replace with"));
  // After them, as GTK takes it as the name of what comes next.
  count_ = new wxStaticText(this, wxID_ANY, "", wxDefaultPosition,
                            wxDefaultSize, wxALIGN_RIGHT);
  first->Insert(0, count_, 1, wxALIGN_CENTRE_VERTICAL | wxLEFT, gap);
  second_->Add(buttons, 1, wxLEFT | wxBOTTOM, gap);
  second_->Add(with_, 1, wxLEFT | wxRIGHT | wxBOTTOM, gap);
  // Under the field above, whatever its buttons take.
  const int side = tools_.front()->GetBestSize().x + gap / 4;
  second_->AddSpacer(side * static_cast<int>(tools_.size()));

  auto* both = new wxBoxSizer(wxVERTICAL);
  both->Add(first, 0, wxEXPAND);
  both->Add(second_, 0, wxEXPAND);
  SetSizer(both);
#ifdef __WXMSW__
  SizeControls(this);
#endif
  wanted_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    handlers_.find(/*forward=*/true, /*typed=*/true);
  });
  ShowReplacing(false);
  Hide();
}

void FindBar::Restyle() {
  const Theme& colours = Colours();
  SetBackgroundColour(colours.surface);
  for (auto* field : {wanted_, with_}) field->SetFont(UiFont(10.5));
  for (auto* button : {one_, all_}) button->SetFont(UiFont(10));
  count_->SetFont(UiFont(9.5));
  count_->SetForegroundColour(colours.muted);
  for (auto* tool : tools_) tool->Restyle();
}

void FindBar::ShowReplacing(bool on) {
  second_->ShowItems(on);
  Layout();
}

void FindBar::Open(const wxString& wanted, bool replacing) {
  ShowReplacing(replacing);
  Show();
  if (!wanted.empty()) wanted_->ChangeValue(wanted);
  wanted_->SetFocus();
  wanted_->SelectAll();
}

void FindBar::Tell(const Editor::Place& place) {
  const bool none = place.all == 0 && !Wanted().empty();
  count_->SetForegroundColour(none ? Colours().warning : Colours().muted);
  count_->SetLabel(none             ? Tr("No matches")
                   : place.all == 0 ? wxString()
                                    : Tr("{0} of {1}", place.at, place.all));
  one_->Enable(place.all > 0);
  all_->Enable(place.all > 0);
  Layout();
}

bool FindBar::HandleKey(const wxKeyEvent& event) {
  const bool replacing = with_->HasFocus();
  if (!replacing && !wanted_->HasFocus()) return false;
  switch (event.GetKeyCode()) {
    case WXK_ESCAPE:
      handlers_.close();
      return true;
    case WXK_RETURN:
    case WXK_NUMPAD_ENTER:
      if (replacing) {
        handlers_.replace(/*all=*/event.ControlDown());
      } else {
        handlers_.find(!event.ShiftDown(), /*typed=*/false);
      }
      return true;
    case WXK_TAB:
      if (!with_->IsShown()) return false;
      (replacing ? wanted_ : with_)->SetFocus();
      return true;
    default:
      return false;
  }
}

}  // namespace mandua::gui
