#include "desktop/settings_dialog.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/display.h>
#include <wx/fontenum.h>
#include <wx/msgdlg.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <algorithm>
#include <array>
#include <initializer_list>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "mandua/pdf.h"
#include "mandua/trash_period.h"

#ifdef __WXMSW__
#include "desktop/controls_windows.h"
#endif
#include "desktop/language.h"
#include "desktop/system_look.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"

#ifdef __WXGTK__
#include <gtk/gtk.h>

#include "remind/background.h"
#endif

namespace mandua::gui {

SettingsDialog::SettingsDialog(wxWindow* parent, Settings& settings,
                               const std::filesystem::path& notes,
                               Workspace& workspace,
                               std::function<void()> apply,
                               std::function<void(wxWindow*)> set_up_sync)
    : wxDialog(parent, wxID_ANY, Tr("Settings")),
      body_(new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition,
                                 wxDefaultSize, wxVSCROLL | wxBORDER_NONE)),
      glide_(new Glide(body_, ScrolledTarget(body_))) {
  MatchTitleBar(this);
#ifdef __WXGTK__
  // One that hides would not tell that there is more.
  gtk_scrolled_window_set_overlay_scrolling(
      GTK_SCROLLED_WINDOW(body_->m_widget), FALSE);
#endif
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
    return list;
  };
  const auto names = [](std::initializer_list<const char*> values) {
    wxArrayString list;
    for (const char* value : values) list.Add(Tr(value));
    return list;
  };

  const auto heading = [&](const wxString& title) {
    auto* text = new wxStaticText(body_, wxID_ANY, title);
    text->SetForegroundColour(Colours().muted);
    grid->Add(text, 0, grid->IsEmpty() ? 0 : wxTOP, Px(this, 10));
    grid->AddSpacer(0);
  };

  heading(Tr("Appearance"));
  auto* first =
      choice(Tr("Theme"), names({Mark("System"), Mark("Light"), Mark("Dark")}),
             settings.theme == "light"  ? Tr("Light")
             : settings.theme == "dark" ? Tr("Dark")
                                        : Tr("System"),
             [&settings](int index, const wxString&) {
               settings.theme = kThemeNames[index];
               ResolveTheme(settings, SystemIsLight());
             });
  const auto capital = [](const wxString& name) {
    return name.Left(1).Upper() + name.Mid(1);
  };
  wxArrayString accents;
  for (const char* name : {Mark("coral"), Mark("violet"), Mark("blue"),
                           Mark("green"), Mark("orange")}) {
    accents.Add(capital(Tr(name)));
  }
  choice(Tr("Accent colour"), accents, capital(Tr(settings.accent)),
         [&settings](int index, const wxString&) {
           settings.accent =
               std::array{"coral", "violet", "blue", "green",
                          "orange"}[static_cast<std::size_t>(index)];
         });
  wxArrayString zooms;
  for (int zoom = kMinZoom; zoom <= kMaxZoom; ++zoom) {
    zooms.Add(Percentage(zoom));
  }
  choice(Tr("Zoom"), zooms, Percentage(settings.zoom),
         [this, &settings](int index, const wxString&) {
           settings.zoom = kMinZoom + index;
           // Once it is applied.
           CallAfter([this] {
             Rescale();
           });
         });
  wxArrayString languages;
  for (const char* setting : kLanguages) {
    languages.Add(Utf(LanguageName(setting)));
  }
  choice(Tr("Language (after reopening)"), languages,
         Utf(LanguageName(settings.language)),
         [&settings](int index, const wxString&) {
           settings.language = kLanguages[index];
         });
  toggle(Tr("System title bar (after reopening)"), &Settings::system_title_bar);
  heading(Tr("Editor"));
  const wxString font = wxString::FromUTF8(settings.editor_font.c_str());
  auto* fonts = choice(Tr("Editor font"), wxArrayString(1, &font), font,
                       [&settings](int, const wxString& value) {
                         settings.editor_font = value.utf8_string();
                       });
  // As wide with one as with all of them.
  fonts->SetMinSize(wxSize(Px(this, 180), -1));
  // There may be hundreds, which take longer than all the rest: they come once
  // the window is there.
  body_->Bind(wxEVT_PAINT,
              [this, fonts, font, asked = false](wxPaintEvent& event) mutable {
                event.Skip();
                if (std::exchange(asked, true)) return;
                CallAfter([fonts, font] {
                  wxArrayString names = wxFontEnumerator::GetFacenames();
                  names.Sort();
                  if (names.Index(font) == wxNOT_FOUND) names.Insert(font, 0);
                  const wxString chosen = fonts->GetStringSelection();
                  fonts->Set(names);
                  fonts->SetStringSelection(chosen);
                });
              });
  number(Tr("Font size"), &Settings::font_size, 8, 32, 1);
  number(Tr("Column width"), &Settings::line_width, 480, 1600, 20);
  toggle(Tr("Live preview"), &Settings::live_preview);
  toggle(Tr("Formatting bar"), &Settings::format_bar);
  toggle(Tr("Line numbers"), &Settings::line_numbers);
  toggle(Tr("Word wrap"), &Settings::word_wrap);
  choice(Tr("Tab width"), names({"2", "4", "8"}),
         wxString::Format("%d", settings.tab_width),
         [&settings](int, const wxString& value) {
           settings.tab_width = wxAtoi(value);
         });
  number(Tr("Autosave delay (ms)"), &Settings::autosave_ms, 200, 10000, 100);
  toggle(Tr("Vim mode"), &Settings::vim_mode);
  heading(Tr("Notes"));
  toggle(Tr("Open on Home"), &Settings::start_home);
  toggle(Tr("Backlinks panel"), &Settings::backlinks);
  toggle(Tr("Automatic sync"), &Settings::auto_sync);
#ifdef __WXGTK__
  toggle(Tr("Keep running with the window closed"), &Settings::stay_open);
#endif
  auto* server = new wxButton(body_, wxID_ANY, Tr("Set Up..."));
  server->Bind(wxEVT_BUTTON,
               [this, set_up_sync = std::move(set_up_sync)](wxCommandEvent&) {
                 set_up_sync(this);
               });
  row(Tr("Always-on device"), server);
  heading(Tr("Trash"));
  AddTrash(grid, workspace);
#ifdef __WXGTK__
  heading(Tr("Reminders"));
  toggle(Tr("Remind of tasks"), &Settings::reminders);
  auto* closed = new wxCheckBox(body_, wxID_ANY, "");
  closed->SetValue(remind::InBackground());
  // It has to be installed for that.
  closed->Enable(!remind::BackgroundCommand().empty());
  closed->Bind(wxEVT_CHECKBOX, [closed](wxCommandEvent&) {
    try {
      closed->GetValue() ? remind::TurnOnBackground()
                         : remind::TurnOffBackground();
    } catch (const std::exception& error) {
      closed->SetValue(remind::InBackground());
      wxMessageBox(Utf(error.what()), "Mandu'a", wxOK | wxICON_WARNING);
    }
  });
  row(Tr("Also when Mandu'a is closed"), closed);
#endif
  heading(Tr("PDF files: custom format"));
  AddPdf(grid, notes);

  auto* margin = new wxBoxSizer(wxVERTICAL);
  margin->Add(grid, 0, wxEXPAND | wxALL, Px(this, 24));
  body_->SetSizer(margin);
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(body_, 1, wxEXPAND);
  // Not a panel, which the keyboard would stop at.
  auto* line = new wxWindow(this, wxID_ANY, wxDefaultPosition, wxSize(-1, 1));
  line->DisableFocusFromKeyboard();
  line->SetBackgroundColour(Colours().border);
  sizer->Add(line, 0, wxEXPAND);
  auto* close = new wxButton(this, wxID_CANCEL, Tr("Close"));
  sizer->Add(close, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT, Px(this, 24));
  sizer->Insert(2, 0, Px(this, 12));
  sizer->AddSpacer(Px(this, 16));
  SetSizer(sizer);
  Rescale();
  CentreOnParent();
  first->SetFocus();
}

void SettingsDialog::AddTrash(wxFlexGridSizer* grid, Workspace& workspace) {
  const auto row = [&](const wxString& label, wxWindow* control) {
    auto* name = new wxStaticText(body_, wxID_ANY, label);
    grid->Add(name, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(control, 0, wxEXPAND);
    return name;
  };
  const auto usual = UsualTrashDays();
  wxArrayString names;
  for (const auto& days : usual) names.Add(Utf(TrashDaysName(days)));
  names.Add(Tr("Other..."));
  auto* list =
      new wxChoice(body_, wxID_ANY, wxDefaultPosition, wxDefaultSize, names);
  row(Tr("Erase from the trash"), list);
  auto* spin = new wxSpinCtrl(body_);
  spin->SetRange(kFewestTrashDays, kMostTrashDays);
  auto* days_name = row(Tr("Days"), spin);
  auto* about = new wxStaticText(body_, wxID_ANY, "");
  grid->AddSpacer(0);
  grid->Add(about, 0, wxEXPAND);

  const auto days = workspace.TrashDays();
  const auto known = std::ranges::find(usual, days);
  list->SetSelection(static_cast<int>(known - usual.begin()));
  spin->SetValue(days.value_or(30));
  const auto tell = [this, &workspace, about](const std::string& problem) {
    auto text = problem.empty() ? workspace.TrashNotice() : problem;
    about->SetForegroundColour(text.empty() ? Colours().muted
                                            : Colours().warning);
    if (text.empty()) text = AboutTrashDays(workspace.TrashDays());
    about->SetLabelText(Utf(text));
    about->Wrap(Px(this, 190));
  };
  const auto show_days = [spin, days_name, list, usual] {
    const bool other = list->GetSelection() == static_cast<int>(usual.size());
    spin->Show(other);
    days_name->Show(other);
  };
  const auto keep = [this, &workspace, tell,
                     show_days](std::optional<int> chosen) {
    std::string problem;
    try {
      workspace.SetTrashDays(chosen);
      // Marks what is already older, so that it can be told.
      workspace.CheckTrash();
    } catch (const std::exception& error) {
      problem = error.what();
    }
    tell(problem);
    show_days();
    Rescale();
  };
  list->Bind(wxEVT_CHOICE, [usual, spin, keep](wxCommandEvent& event) {
    const auto index = static_cast<std::size_t>(event.GetSelection());
    keep(index < usual.size() ? usual[index]
                              : std::optional<int>(spin->GetValue()));
  });
  spin->Bind(wxEVT_SPINCTRL, [spin, keep](wxSpinEvent&) {
    keep(spin->GetValue());
  });
  tell("");
  show_days();
}

void SettingsDialog::AddPdf(wxFlexGridSizer* grid,
                            const std::filesystem::path& notes) {
  auto* problem = new wxStaticText(body_, wxID_ANY, "");
  problem->SetForegroundColour(Colours().warning);
  const auto tell = [this, problem](const wxString& text) {
    problem->SetLabel(text);
    problem->Wrap(Px(this, 380));
    problem->Show(!text.empty());
  };
  auto format = std::make_shared<pdf::Format>();
  try {
    *format = pdf::LoadFormat(notes);
    tell("");
  } catch (const std::exception& error) {
    // Written by hand: it is theirs to correct, not ours to replace.
    tell(Utf(error.what()));
    grid->Add(problem, 0, wxALIGN_CENTER_VERTICAL);
    grid->AddSpacer(0);
    return;
  }
  const auto save = [this, notes, format, tell] {
    try {
      pdf::SaveFormat(notes, *format);
      tell("");
    } catch (const std::exception& error) {
      tell(Utf(error.what()));
    }
    Rescale();
  };
  const auto row = [&](const wxString& label, wxWindow* control) {
    grid->Add(new wxStaticText(body_, wxID_ANY, label), 0,
              wxALIGN_CENTER_VERTICAL);
    grid->Add(control, 0, wxEXPAND);
  };

  wxArrayString papers;
  papers.Add("A4");
  papers.Add("A5");
  papers.Add(Tr("Letter"));
  papers.Add(Tr("Legal"));
  papers.Add(Tr("Phone"));
  auto* paper =
      new wxChoice(body_, wxID_ANY, wxDefaultPosition, wxDefaultSize, papers);
  paper->SetSelection(static_cast<int>(
      std::ranges::find(pdf::kPapers, format->paper) - pdf::kPapers));
  paper->Bind(wxEVT_CHOICE, [format, save](wxCommandEvent& event) {
    format->paper = pdf::kPapers[event.GetSelection()];
    save();
  });
  row(Tr("Paper"), paper);

  const auto number = [&](const wxString& label, double value, double low,
                          double high, double step, auto set) {
    auto* spin = new wxSpinCtrlDouble(body_);
    spin->SetDigits(step < 1 ? 1 : 0);
    spin->SetRange(low, high);
    spin->SetIncrement(step);
    spin->SetValue(value);
    spin->Bind(wxEVT_SPINCTRLDOUBLE, [set, save](wxSpinDoubleEvent& event) {
      set(event.GetValue());
      save();
    });
    row(label, spin);
  };
  number(Tr("Margin (mm)"), format->margins.top, 5, 60, 1,
         [format](double all) {
           format->margins = {all, all, all, all};
         });
  number(Tr("Text size"), format->text_size, 7, 20, 0.5, [format](double size) {
    format->text_size = size;
  });

  const auto toggle = [&](const wxString& label, bool value, auto set) {
    auto* box = new wxCheckBox(body_, wxID_ANY, "");
    box->SetValue(value);
    box->Bind(wxEVT_CHECKBOX, [set, save](wxCommandEvent& event) {
      set(event.IsChecked());
      save();
    });
    row(label, box);
  };
  toggle(Tr("Page numbers"), format->footer != "", [format](bool on) {
    format->footer = on ? std::nullopt : std::optional<std::string>("");
  });
  toggle(Tr("Table of contents"), format->contents, [format](bool on) {
    format->contents = on;
  });
  grid->Add(problem, 0, wxALIGN_CENTER_VERTICAL);
  grid->AddSpacer(0);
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
#ifdef __WXMSW__
  SizeControls(this);
#endif
  // Rows that do not fit on the screen are reached by scrolling.
  const int limit = wxDisplay(this).GetClientArea().height - Px(this, 130);
  const wxSize content = body_->GetSizer()->CalcMin();
  const bool scrolls = content.y > limit;
  body_->SetScrollRate(0, 1);
  body_->SetVirtualSize(content);
  body_->SetMinSize(
      wxSize(std::max(Px(this, 420), content.x) + (scrolls ? Px(this, 16) : 0),
             std::min(content.y, limit)));
  FitDialog(this);
}

}  // namespace mandua::gui
