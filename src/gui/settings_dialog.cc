#include "gui/settings_dialog.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/fontenum.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>

#include <initializer_list>
#include <string>
#include <utility>

#include "gui/theme.h"

namespace mandua::gui {

SettingsDialog::SettingsDialog(wxWindow* parent, Settings& settings,
                               std::function<void()> apply,
                               std::function<void(wxWindow*)> set_up_sync)
    : wxDialog(parent, wxID_ANY, "Settings") {
  auto* grid = new wxFlexGridSizer(2, Px(this, 10), Px(this, 24));
  grid->AddGrowableCol(1);
  const auto row = [&](const wxString& label, wxWindow* control) {
    grid->Add(new wxStaticText(this, wxID_ANY, label), 0,
              wxALIGN_CENTER_VERTICAL);
    grid->Add(control, 0, wxEXPAND);
  };
  const auto toggle = [&](const wxString& label, bool Settings::* field) {
    auto* box = new wxCheckBox(this, wxID_ANY, "");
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
    auto* spin = new wxSpinCtrl(this);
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
  };
  const auto choice = [&](const wxString& label, const wxArrayString& names,
                          const wxString& current,
                          std::function<void(int, const wxString&)> set) {
    auto* list =
        new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, names);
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
  number("Zoom", &Settings::zoom, kMinZoom, kMaxZoom, 1);
  wxArrayString fonts = wxFontEnumerator::GetFacenames();
  fonts.Sort();
  const wxString font = wxString::FromUTF8(settings.editor_font.c_str());
  if (fonts.Index(font) == wxNOT_FOUND) fonts.Insert(font, 0);
  choice("Editor font", fonts, font, [&settings](int, const wxString& value) {
    settings.editor_font = value.utf8_string();
  });
  number("Font size", &Settings::font_size, 8, 32, 1);
  number("Column width", &Settings::line_width, 480, 1600, 20);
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
  auto* server = new wxButton(this, wxID_ANY, "Set Up...");
  server->Bind(wxEVT_BUTTON,
               [this, set_up_sync = std::move(set_up_sync)](wxCommandEvent&) {
                 set_up_sync(this);
               });
  row("Sync server", server);

  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(grid, 0, wxEXPAND | wxALL, Px(this, 24));
  auto* close = new wxButton(this, wxID_CANCEL, "Close");
  sizer->Add(close, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM,
             Px(this, 24));
  SetSizerAndFit(sizer);
  SetMinSize(wxSize(Px(this, 420), -1));
  Fit();
  CentreOnParent();
  vim->SetFocus();
}

}  // namespace mandua::gui
