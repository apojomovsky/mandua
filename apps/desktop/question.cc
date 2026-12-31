#include "desktop/question.h"

#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <algorithm>

#include "desktop/theme.h"
#ifdef __WXMSW__
#include "desktop/controls_windows.h"
#endif

namespace mandua::gui {

Question::Question(wxWindow* parent, const wxString& title, const Words& words,
                   bool harmless)
    : Popup(parent, title) {
  SetBackgroundColour(Colours().outline);
  auto* panel = new wxPanel(this);
  panel->SetBackgroundColour(Colours().popup);
  auto* column = new wxBoxSizer(wxVERTICAL);
  const auto say = [&](const wxString& text, const wxFont& font,
                       const wxColour& colour, int above) {
    auto* label = new wxStaticText(panel, wxID_ANY, "");
    label->SetFont(font);
    label->SetForegroundColour(colour);
    // Names of notes may have an ampersand.
    label->SetLabelText(text);
    label->Wrap(Px(this, 440));
    column->Add(label, 0, wxLEFT | wxRIGHT | wxTOP, Px(this, above));
  };
  say(words.question, UiFont(12, wxFONTWEIGHT_BOLD), Colours().bright, 20);
  if (!words.details.empty()) {
    auto* gap = new wxBoxSizer(wxVERTICAL);
    std::swap(gap, column);
    say(words.details, UiFont(10.5), Colours().muted, 0);
    std::swap(gap, column);
    column->Add(gap, 0, wxLEFT | wxRIGHT, Px(this, 20));
    gap->PrependSpacer(Px(this, 8));
  }
  no_ = new wxButton(panel, wxID_NO, words.no);
  yes_ = new wxButton(panel, wxID_OK, words.yes);
  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->AddStretchSpacer();
  for (auto* button : {no_, yes_}) {
    button->SetFont(UiFont(10.5));
    const int text = button->GetTextExtent(button->GetLabelText()).x;
    button->SetMinSize(
        wxSize(std::max(Px(this, 110), text + Px(this, 32)), Px(this, 34)));
    buttons->Add(button, 0, wxLEFT, Px(this, 10));
  }
  column->Add(buttons, 0, wxEXPAND | wxALL, Px(this, 20));
  column->SetMinSize(Px(this, 360), -1);
  panel->SetSizer(column);
  auto* outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(panel, 1, wxEXPAND | wxALL, 1);
#ifdef __WXMSW__
  SizeControls(this);
#endif
  SetSizerAndFit(outer);
  CentreOnParent();
  Bind(wxEVT_CHAR_HOOK, &Question::HandleKey, this);
  no_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    EndModal(wxID_NO);
  });
  (harmless ? yes_ : no_)->SetFocus();
}

bool Question::Ask() {
  return ShowModal() == wxID_OK;
}

std::optional<bool> Question::Choose() {
  const int answer = ShowModal();
  if (answer == wxID_CANCEL) return std::nullopt;
  return answer == wxID_OK;
}

void Question::HandleKey(wxKeyEvent& event) {
  switch (event.GetKeyCode()) {
    case WXK_ESCAPE:
      return EndModal(wxID_CANCEL);
    case WXK_RETURN:
    case WXK_NUMPAD_ENTER:
      return EndModal(yes_->HasFocus() ? wxID_OK : wxID_NO);
    case WXK_LEFT:
      return no_->SetFocus();
    case WXK_RIGHT:
      return yes_->SetFocus();
    case WXK_TAB:
      return (yes_->HasFocus() ? no_ : yes_)->SetFocus();
    default:
      event.Skip();
  }
}

}  // namespace mandua::gui
