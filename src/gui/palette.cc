#include "gui/palette.h"

#include <wx/sizer.h>

#include <utility>

#include "gui/theme.h"

namespace mandua::gui {

Palette::Palette(wxWindow* parent, const wxString& hint, Provider provider,
                 const wxString& initial)
    : wxDialog(parent, wxID_ANY, "Quick open", wxDefaultPosition, wxDefaultSize,
               wxBORDER_NONE),
      provider_(std::move(provider)) {
  SetBackgroundColour(Colours().border);
  auto* panel = new wxPanel(this);
  panel->SetBackgroundColour(Colours().sidebar);
  query_ = new wxTextCtrl(panel, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                          wxTE_PROCESS_ENTER);
  query_->SetFont(UiFont(12));
  query_->SetHint(hint);
  list_ = new NoteList(panel, &Theme::sidebar);
  list_->SetHandlers({nullptr,
                      [this](const ListItem& item) {
                        choice_ = item;
                        EndModal(wxID_OK);
                      },
                      nullptr, nullptr});
  query_->ChangeValue(initial);
  query_->SelectAll();

  auto* inner = new wxBoxSizer(wxVERTICAL);
  inner->Add(query_, 0, wxEXPAND | wxALL, Px(this, 10));
  inner->Add(list_, 1, wxEXPAND | wxBOTTOM, Px(this, 6));
  panel->SetSizer(inner);
  auto* outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(panel, 1, wxEXPAND | wxALL, 1);
  SetSizer(outer);

  SetSize(wxSize(Px(this, 580), Px(this, 380)));
  const wxRect frame = parent->GetScreenRect();
  SetPosition(wxPoint(frame.x + (frame.width - GetSize().x) / 2,
                      frame.y + Px(this, 90)));

  query_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    RefreshRows();
  });
  query_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) {
    list_->Activate();
  });
  Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& event) {
    if (event.GetKeyCode() == WXK_ESCAPE) {
      EndModal(wxID_CANCEL);
    } else if (event.GetKeyCode() == WXK_UP) {
      list_->Move(-1);
    } else if (event.GetKeyCode() == WXK_DOWN) {
      list_->Move(1);
    } else {
      event.Skip();
    }
  });
  RefreshRows();
  query_->SetFocus();
}

std::optional<ListItem> Palette::Choose() {
  choice_.reset();
  ShowModal();
  return choice_;
}

void Palette::RefreshRows() {
  auto items = provider_(query_->GetValue());
  const wxString first = items.empty() ? wxString() : items.front().key;
  list_->SetItems(std::move(items), first);
}

}  // namespace mandua::gui
