#include "desktop/settings_dialog.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/display.h>
#include <wx/fontenum.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>

#include <algorithm>
#include <initializer_list>
#include <string>
#include <utility>

#include "desktop/theme.h"

namespace mandua::gui {

SettingsDialog::SettingsDialog(wxWindow* parent, Settings& settings,
                               std::function<void()> apply,
                               std::function<void(wxWindow*)> set_up_sync)
    : wxDialog(parent, wxID_ANY, "Settings"),
      body_(new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition,
                                 wxDefaultSize, wxVSCROLL | wxBORDER_NONE)),
      glide_(new Glide(body_, ScrolledTarget(body_))) {
  auto* grid = new wxFlexGridSizer(2, Px(this, 10), Px(this, 24));
  grid->AddGrowableCol(1);
  const auto row = [&](const wxString& label, wxWindow* control) {
    grid->Add(new wxStaticText(body_, wxID_ANY, label), 0,
              wxALIGN_CENTER_VERTICAL);
    grid->Add(control, 0, wxEXPAND);
  };
  const auto toggle = [&](const wxString& label, bool Settings::* field) {
    auto* box = new wxCheckBox(body_, wxID_ANY, "");
    box->SetValue(settings.*field);
    box->Bind(wxEVT_CHECKBOX, [&settings, field, apply](wxCommandEvent& event) {
      settings.*field = event.IsChecked();
      apply();
    });
    row(label, box);
    return box;
  };
  const auto number = [&](const wxString& label, int Settings::* field, int low,
                          int high, int step) {
    auto* spin = new wxSpinCtrl(body_);
    spin->SetRange(low, high);
    spin->SetIncrement(step);
    spin->SetValue(settings.*field);
    spin->Bind(wxEVT_SPINCTRL,
               [&settings, field, apply, spin](wxSpinEvent& event) {
                 settings.*field = spin->GetValue();
                 apply();
                 event.Skip();
               });
    row(label, spin);
    return spin;
  };
  const auto choice = [&](const wxString& label, const wxArrayString& names,
                          const wxString& current,
                          std::function<void(int, const wxString&)> set) {
    auto* list =
        new wxChoice(body_, wxID_ANY, wxDefaultPosition, wxDefaultSize, names);
    list->SetStringSelection(current);
    list->Bind(wxEVT_CHOICE,
               [set = std::move(set), apply](wxCommandEvent& event) {
                 set(event.GetSelection(), event.GetString());
                 apply();
               });
    row(label, list);
  };
  const auto names = [](std::initializer_list<const char*> values) {
    wxArrayString list;
    for (const char* value : values) list.Add(value);
    return list;
  };

  auto* vim = toggle("Vim mode", &Settings::vim_mode);
  choice("Theme", names({"Dark", "Light"}),
         settings.light_theme ? "Light" : "Dark",
         [&settings](int index, const wxString&) {
           settings.light_theme = index == 1;
         });
  choice("Accent colour", names({"violet", "blue", "green", "orange"}),
         settings.accent, [&settings](int, const wxString& value) {
           settings.accent = value.ToStdString();
         });
  // Runs before the handler that changes the setting, so it waits for it.
  number("Zoom", &Settings::zoom, kMinZoom, kMaxZoom, 1)
      ->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent& event) {
        CallAfter([this] {
          Rescale();
        });
        event.Skip();
      });
  wxArrayString fonts = wxFontEnumerator::GetFacenames();
  fonts.Sort();
  const wxString font = wxString::FromUTF8(settings.editor_font.c_str());
  if (fonts.Index(font) == wxNOT_FOUND) fonts.Insert(font, 0);
  choice("Editor font", fonts, font, [&settings](int, const wxString& value) {
    settings.editor_font = value.utf8_string();
  });
  number("Font size", &Settings::font_size, 8, 32, 1);
  number("Column width", &Settings::line_width, 480, 1600, 20);
  toggle("Live preview", &Settings::live_preview);
  toggle("Formatting bar", &Settings::format_bar);
  toggle("Line numbers", &Settings::line_numbers);
  toggle("Word wrap", &Settings::word_wrap);
  toggle("Backlinks panel", &Settings::backlinks);
  choice("Tab width", names({"2", "4", "8"}),
         wxString::Format("%d", settings.tab_width),
         [&settings](int, const wxString& value) {
           settings.tab_width = wxAtoi(value);
         });
  number("Autosave delay (ms)", &Settings::autosave_ms, 200, 10000, 100);
  toggle("Automatic sync", &Settings::auto_sync);
  auto* server = new wxButton(body_, wxID_ANY, "Set Up...");
  server->Bind(wxEVT_BUTTON,
               [this, set_up_sync = std::move(set_up_sync)](wxCommandEvent&) {
                 set_up_sync(this);
               });
  row("Sync server", server);

  auto* margin = new wxBoxSizer(wxVERTICAL);
  margin->Add(grid, 0, wxEXPAND | wxALL, Px(this, 24));
  body_->SetSizer(margin);
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(body_, 1, wxEXPAND);
  auto* close = new wxButton(this, wxID_CANCEL, "Close");
  sizer->Add(close, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM,
             Px(this, 24));
  SetSizer(sizer);
  Rescale();
  CentreOnParent();
  vim->SetFocus();
}

void SettingsDialog::Rescale() {
  const wxFont font = UiFont(10);
  for (wxWindow* parent :
       {static_cast<wxWindow*>(this), static_cast<wxWindow*>(body_)}) {
    for (auto* child : parent->GetChildren()) {
      child->SetFont(font);
      child->InvalidateBestSize();
    }
  }
  // Rows that do not fit on the screen are reached by scrolling.
  const int limit = wxDisplay(this).GetClientArea().height - Px(this, 130);
  const wxSize content = body_->GetSizer()->CalcMin();
  const bool scrolls = content.y > limit;
  body_->SetScrollRate(0, 1);
  body_->SetVirtualSize(content);
  body_->SetMinSize(
      wxSize(std::max(Px(this, 420), content.x) + (scrolls ? Px(this, 16) : 0),
             std::min(content.y, limit)));
  SetMinSize(wxDefaultSize);
  Fit();
  Layout();
}

}  // namespace mandua::gui
