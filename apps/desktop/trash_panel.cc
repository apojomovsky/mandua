#include "desktop/trash_panel.h"

#include <wx/button.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <utility>

#include "desktop/language.h"
#include "desktop/markdown_view.h"
#include "desktop/theme.h"

namespace mandua::gui {

TrashPanel::TrashPanel(wxWindow* parent, const Settings& settings,
                       Handlers handlers)
    : wxPanel(parent),
      handlers_(std::move(handlers)),
      head_(new wxPanel(this)),
      about_(new wxStaticText(head_, wxID_ANY, "", wxDefaultPosition,
                              wxDefaultSize, wxST_ELLIPSIZE_END)),
      erase_(new wxButton(head_, wxID_ANY, Tr("Erase..."))),
      restore_(new wxButton(head_, wxID_ANY, Tr("Restore"))),
      line_(new wxWindow(this, wxID_ANY, wxDefaultPosition, wxSize(-1, 1),
                         wxBORDER_NONE)),
      view_(new SmoothView(this)),
      text_(new MarkdownView(view_, {}, settings)) {
  line_->SetCanFocus(false);
  erase_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    handlers_.erase();
  });
  restore_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    handlers_.restore();
  });
  // Links lead nowhere from here.
  text_->OnFollow([](const std::string&) {});
  text_->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& event) {
    if (!handlers_.key(event)) event.Skip();
  });
  auto* head = new wxBoxSizer(wxHORIZONTAL);
  head->Add(about_, 1, wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT, FromDIP(18));
  head->Add(erase_, 0, wxALIGN_CENTRE_VERTICAL);
  head->Add(restore_, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT,
            FromDIP(10));
  auto* padded = new wxBoxSizer(wxVERTICAL);
  padded->Add(head, 1, wxEXPAND | wxTOP | wxBOTTOM, FromDIP(10));
  head_->SetSizer(padded);
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(head_, 0, wxEXPAND);
  sizer->Add(line_, 0, wxEXPAND);
  sizer->Add(view_, 1, wxEXPAND);
  SetSizer(sizer);
}

void TrashPanel::Show(const Content& content) {
  const bool thing = !content.about.empty();
  about_->SetLabelText(content.about);
  about_->SetToolTip(content.about);
  head_->Show(thing);
  line_->Show(thing);
  Layout();
  text_->SetRoot(content.root);
  // The deletion tells it apart from another note with the same name.
  text_->Render(content.from, content.text, Px(this, 18));
  if (GetName() != Utf(content.id)) view_->MoveTo(0);
  SetName(Utf(content.id));
}

void TrashPanel::Focus() {
  text_->SetFocus();
}

void TrashPanel::Restyle() {
  const Theme& colours = Colours();
  for (wxWindow* window :
       {static_cast<wxWindow*>(this), static_cast<wxWindow*>(head_),
        static_cast<wxWindow*>(about_), static_cast<wxWindow*>(view_)}) {
    window->SetBackgroundColour(colours.surface);
  }
  line_->SetBackgroundColour(colours.border);
  about_->SetFont(UiFont(9.5));
  about_->SetForegroundColour(colours.muted);
  for (auto* button : {erase_, restore_}) button->SetFont(UiFont(10.5));
  Layout();
}

}  // namespace mandua::gui
