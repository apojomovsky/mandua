#include "desktop/palette.h"

#include <wx/sizer.h>

#include <algorithm>
#include <utility>

#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/theme.h"
#ifdef __WXMSW__
#include "desktop/controls_windows.h"
#endif

namespace mandua::gui {

namespace {

constexpr int kWidth = 580;
constexpr int kPeekWidth = 420;
constexpr int kPause = 60;

}  // namespace

Palette::Palette(wxWindow* parent, const wxString& hint, Provider provider,
                 const wxString& initial, std::optional<Preview> preview)
    : Popup(parent, Tr("Quick open")),
      provider_(std::move(provider)),
      preview_(std::move(preview)),
      pause_(this) {
  SetBackgroundColour(Colours().outline);
  auto* panel = new wxPanel(this);
  panel->SetBackgroundColour(Colours().popup);
  query_ = new wxTextCtrl(panel, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                          wxTE_PROCESS_ENTER);
  query_->SetFont(UiFont(12));
  // A focused field does not show its own hint.
  hint_ = new wxStaticText(panel, wxID_ANY, hint);
  hint_->SetFont(UiFont(9.5));
  hint_->SetForegroundColour(Colours().muted);
  list_ = new NoteList(panel, &Theme::popup);
  list_->SetHandlers({nullptr,
                      [this](const ListItem& item) {
                        choice_ = item;
                        EndModal(wxID_OK);
                      },
                      nullptr, nullptr});
  NameIt(query_, hint_);
  NameIt(list_, Tr("Results"));
  query_->ChangeValue(initial);
  query_->SelectAll();

  auto* inner = new wxBoxSizer(wxVERTICAL);
  inner->Add(query_, 0, wxEXPAND | wxALL, Px(this, 10));
  inner->Add(hint_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, Px(this, 12));
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(list_, 1, wxEXPAND | wxBOTTOM, Px(this, 6));
  if (preview_) {
    divider_ = new wxWindow(panel, wxID_ANY, wxDefaultPosition, wxSize(1, 1),
                            wxBORDER_NONE);
    divider_->SetBackgroundColour(Colours().border);
    divider_->SetCanFocus(false);
    peek_view_ = new SmoothView(panel);
    peek_view_->SetBackgroundColour(Colours().surface);
    peek_view_->SetMinSize(wxSize(Px(this, kPeekWidth), -1));
    peek_ = new MarkdownView(peek_view_, preview_->root, preview_->settings);
    // It follows the list, which has the keys.
    peek_view_->DisableFocusFromKeyboard();
    peek_view_->SetCanFocus(false);
    peek_->SetCanFocus(false);
    NameIt(peek_, Tr("Preview"));
    row->Add(divider_, 0, wxEXPAND);
    row->Add(peek_view_, 0, wxEXPAND);
  }
  inner->Add(row, 1, wxEXPAND);
  panel->SetSizer(inner);
  auto* outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(panel, 1, wxEXPAND | wxALL, 1);
  SetSizer(outer);
#ifdef __WXMSW__
  SizeControls(this);
#endif

  Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
    ShowSelected();
  });
  query_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    RefreshRows();
  });
  query_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) {
    list_->Activate();
  });
  Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& event) {
    if (other_) {
      const wxString now = query_->GetValue();
      if (const auto query = other_(event, now)) {
        if (*query == now) return EndModal(wxID_CANCEL);
        query_->SetValue(*query);
        query_->SetInsertionPointEnd();
        return;
      }
    }
    if (event.GetKeyCode() == WXK_ESCAPE) {
      EndModal(wxID_CANCEL);
    } else if (event.GetKeyCode() == WXK_UP) {
      Step(-1);
    } else if (event.GetKeyCode() == WXK_DOWN) {
      Step(1);
    } else {
      event.Skip();
    }
  });
  RefreshRows();
  query_->SetFocus();
}

void Palette::Shrink(int rows) {
  rows_ = rows;
  Arrange();
}

std::optional<ListItem> Palette::Choose() {
  choice_.reset();
  ShowModal();
  return choice_;
}

void Palette::RefreshRows() {
  auto items = provider_(query_->GetValue());
  count_ = static_cast<int>(items.size());
  list_->SetItems(std::move(items), "");
  Arrange();
  Step(1);
}

void Palette::Step(int delta) {
  list_->Step(delta);
  if (peek_ != nullptr && peek_view_->IsShown()) pause_.StartOnce(kPause);
}

// Commands have nothing to show, and a small window has no room for it.
void Palette::Arrange() {
  const wxRect frame = GetParent()->GetScreenRect();
  const int wide = Px(this, kWidth + kPeekWidth);
  const bool peek = preview_ && !query_->GetValue().StartsWith(">") &&
                    frame.width >= wide + Px(this, 40);
  const int above = query_->GetEffectiveMinSize().y + hint_->GetBestSize().y +
                    Px(this, 10) * 2 + Px(this, 12);
  // As high as its rows. One that chooses has from three to ten, or ten if it
  // shows a note beside them. Its top stays where it is.
  const int shown = rows_ > 0 ? std::min(rows_, count_)
                    : peek    ? 10
                              : std::clamp(count_, 3, 10);
  const wxSize size(peek ? wide : Px(this, kWidth),
                    above + shown * Px(this, 30) + Px(this, 8));
  if (preview_) {
    divider_->Show(peek);
    peek_view_->Show(peek);
  }
  SetSize(wxRect(
      wxPoint(frame.x + (frame.width - size.x) / 2, frame.y + Px(this, 90)),
      size));
  Layout();
}

void Palette::ShowSelected() {
  const ListItem* item = list_->Current();
  preview_->show(*peek_, item != nullptr ? *item : ListItem{});
}

}  // namespace mandua::gui
