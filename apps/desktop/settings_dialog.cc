#include "desktop/settings_dialog.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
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
#include "desktop/login.h"
#include "desktop/names.h"
#include "desktop/system_look.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"
#include "desktop/tray.h"

#ifdef __WXGTK__
#include <gtk/gtk.h>

#include "remind/background.h"
#endif

namespace mandua::gui {

// The names of the sections, one of which is chosen.
class SectionList : public wxWindow {
 public:
  SectionList(wxWindow* parent, std::vector<wxString> names,
              std::function<void(std::size_t)> choose)
      : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                 wxWANTS_CHARS),
        names_(std::move(names)),
        choose_(std::move(choose)) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    Tell();
    Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
      Paint();
    });
    Bind(wxEVT_KEY_DOWN, &SectionList::HandleKey, this);
    const auto repaint = [this](wxFocusEvent& event) {
      Refresh();
      event.Skip();
    };
    Bind(wxEVT_SET_FOCUS, repaint);
    Bind(wxEVT_KILL_FOCUS, repaint);
    Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
      Point(RowAt(event.GetY()));
    });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) {
      Point(-1);
    });
    Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
      SetFocus();
      if (const int row = RowAt(event.GetY()); row >= 0) Choose(row);
    });
  }

  bool AcceptsFocus() const override { return true; }

  // As wide as its names need, and as high as all of them.
  void Measure() {
    int widest = 0;
    for (const auto& name : names_) {
      widest = std::max(widest, GetTextExtent(name).GetWidth());
    }
    SetMinSize(wxSize(
        std::max(widest + 2 * Px(this, kSide + kInside) + 1, Px(this, 150)),
        RowArea(static_cast<int>(names_.size())).y + Px(this, kSide)));
  }

 private:
  static constexpr int kRowHeight = 32;
  // Around the rows, and from there to their text.
  static constexpr int kSide = 8;
  static constexpr int kInside = 12;

  wxRect RowArea(int row) const {
    const int side = Px(this, kSide);
    const int height = Px(this, kRowHeight);
    return {side, Px(this, 16) + row * height,
            GetClientSize().GetWidth() - 2 * side - 1, height};
  }

  int RowAt(int y) const {
    for (int row = 0; row < static_cast<int>(names_.size()); ++row) {
      const auto area = RowArea(row);
      if (y >= area.y && y < area.y + area.height) return row;
    }
    return -1;
  }

  void Point(int row) {
    if (std::exchange(pointed_, row) != row) Refresh();
  }

  void Choose(int row) {
    row = std::clamp(row, 0, static_cast<int>(names_.size()) - 1);
    if (std::exchange(chosen_, row) == row) return;
    Tell();
    Refresh();
    choose_(static_cast<std::size_t>(row));
  }

  // For who listens to the screen.
  void Tell() {
#ifdef __WXGTK__
    atk_object_set_name(
        gtk_widget_get_accessible(GetHandle()),
        names_[static_cast<std::size_t>(chosen_)].utf8_str().data());
#endif
  }

  void HandleKey(wxKeyEvent& event) {
    if (event.HasAnyModifiers()) return event.Skip();
    switch (event.GetKeyCode()) {
      case WXK_UP:
        return Choose(chosen_ - 1);
      case WXK_DOWN:
        return Choose(chosen_ + 1);
      case WXK_HOME:
        return Choose(0);
      case WXK_END:
        return Choose(static_cast<int>(names_.size()) - 1);
      case WXK_TAB:
        Navigate(event.ShiftDown() ? wxNavigationKeyEvent::IsBackward
                                   : wxNavigationKeyEvent::IsForward);
        return;
      case WXK_RIGHT:
      case WXK_RETURN:
      case WXK_NUMPAD_ENTER:
        Navigate();
        return;
      default:
        event.Skip();
    }
  }

  void Paint() {
    wxAutoBufferedPaintDC buffer(this);
    UseScaleOf(buffer, this);
    buffer.SetBackground(wxBrush(Colours().sidebar));
    buffer.Clear();
    wxGCDC dc(buffer);
    const auto size = GetClientSize();
    dc.SetPen(wxPen(Colours().border));
    dc.DrawLine(size.x - 1, 0, size.x - 1, size.y);
    dc.SetFont(GetFont());
    for (int row = 0; row < static_cast<int>(names_.size()); ++row) {
      auto area = RowArea(row);
      const bool chosen = row == chosen_;
      if (chosen || row == pointed_) {
        dc.SetBrush(wxBrush(chosen ? Colours().row : Colours().raised));
        dc.SetPen(chosen && HasFocus() ? wxPen(Colours().accent)
                                       : *wxTRANSPARENT_PEN);
        dc.DrawRoundedRectangle(area, Px(this, 6));
      }
      dc.SetTextForeground(chosen ? Colours().bright : Colours().text);
      area.x += Px(this, kInside);
      dc.DrawLabel(names_[static_cast<std::size_t>(row)], area,
                   wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL);
    }
  }

  std::vector<wxString> names_;
  std::function<void(std::size_t)> choose_;
  int chosen_ = 0;
  int pointed_ = -1;
};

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
  wxFlexGridSizer* grid = nullptr;
  const auto row = [&](const wxString& label, wxWindow* control) {
    auto* name = new wxStaticText(body_, wxID_ANY, label);
    grid->Add(name, 0, wxALIGN_CENTER_VERTICAL);
    NameIt(control, name);
    grid->Add(control, 0, wxEXPAND);
  };
  const auto note = [&](const wxString& text) {
    auto* about = new wxStaticText(body_, wxID_ANY, text);
    about->SetForegroundColour(Colours().muted);
    about->Wrap(Px(this, 190));
    grid->AddSpacer(0);
    grid->Add(about);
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

  const auto section = [&](const wxString& name) {
    grid = new wxFlexGridSizer(2, Px(this, 10), Px(this, 24));
    // What is chosen is in the same place in every section.
    grid->AddGrowableCol(0);
    sections_.push_back({name, grid, nullptr});
  };

  section(Tr("Appearance"));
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
  section(Tr("Editor"));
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
  section(Tr("Notes"));
  toggle(Tr("Open on Home"), &Settings::start_home);
  toggle(Tr("Backlinks panel"), &Settings::backlinks);
  AddTrash(sections_.back(), workspace);
  section(Tr("Devices"));
  toggle(Tr("Automatic sync"), &Settings::auto_sync);
  toggle(Tr("Keep running with the window closed"), &Settings::stay_open);
  auto* login = new wxCheckBox(body_, wxID_ANY, "");
  login->SetValue(StartsAtLogin());
  login->Enable(CanStartAtLogin());
  login->Bind(wxEVT_CHECKBOX, [login](wxCommandEvent&) {
    try {
      StartAtLogin(login->GetValue());
    } catch (const std::exception& error) {
      login->SetValue(StartsAtLogin());
      wxMessageBox(Utf(error.what()), "Mandu'a", wxOK | wxICON_WARNING);
    }
  });
  row(Tr("Start when I log in"), login);
  note(ShowsTray() ? Tr("It starts without a window, with its icon beside "
                        "those of the system, and stays there when you close "
                        "the window.")
                   : Tr("It starts without a window. This desktop does not "
                        "show icons of apps, so open Mandu'a as always to see "
                        "it."));
  auto* server = new wxButton(body_, wxID_ANY, Tr("Devices..."));
  server->Bind(wxEVT_BUTTON,
               [this, set_up_sync = std::move(set_up_sync)](wxCommandEvent&) {
                 set_up_sync(this);
               });
  row(Tr("Connected devices"), server);
  section(Tr("Reminders"));
  toggle(Tr("Remind of tasks"), &Settings::reminders);
#ifdef __WXGTK__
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
#else
  note(
      Tr("Mandu'a reminds while it runs, also with its window closed. To have "
         "it always running, turn on \"Start when I log in\", in Devices."));
#endif
  section("PDF");
  AddPdf(sections_.back(), notes);

  auto* pages = new wxBoxSizer(wxVERTICAL);
  std::vector<wxString> titles;
  for (const auto& each : sections_) {
    each.grid->AddSpacer(0);
    each.grid->Add(Px(this, 190), 0);
    pages->Add(each.grid, 0, wxEXPAND | wxALL, Px(this, 24));
    titles.push_back(each.name);
  }
  body_->SetSizer(pages);
  list_ = new SectionList(this, std::move(titles), [this](std::size_t which) {
    ShowSection(which);
  });
  // The keyboard goes from the sections to what is in them.
  list_->MoveBeforeInTabOrder(body_);
  auto* columns = new wxBoxSizer(wxHORIZONTAL);
  columns->Add(list_, 0, wxEXPAND);
  columns->Add(body_, 1, wxEXPAND);
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(columns, 1, wxEXPAND);
  // Not a panel, which the keyboard would stop at.
  auto* line = new wxWindow(this, wxID_ANY, wxDefaultPosition, wxSize(-1, 1));
  line->SetCanFocus(false);
  line->SetBackgroundColour(Colours().border);
  sizer->Add(line, 0, wxEXPAND);
  auto* close = new wxButton(this, wxID_CANCEL, Tr("Close"));
  sizer->Add(close, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT, Px(this, 24));
  sizer->Insert(2, 0, Px(this, 12));
  sizer->AddSpacer(Px(this, 16));
  SetSizer(sizer);
  Rescale();
  CentreOnParent();
  list_->SetFocus();
}

void SettingsDialog::ShowSection(std::size_t which) {
  section_ = which;
  for (std::size_t i = 0; i < sections_.size(); ++i) {
    body_->GetSizer()->Show(sections_[i].grid, i == which, true);
  }
  if (const auto& shown = sections_[which].shown) shown();
  body_->Scroll(0, 0);
  body_->Layout();
}

void SettingsDialog::AddTrash(Section& section, Workspace& workspace) {
  auto* grid = section.grid;
  const auto row = [&](const wxString& label, wxWindow* control) {
    auto* name = new wxStaticText(body_, wxID_ANY, label);
    grid->Add(name, 0, wxALIGN_CENTER_VERTICAL);
    NameIt(control, name);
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
    Grow();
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
  section.shown = show_days;
}

void SettingsDialog::AddPdf(Section& section,
                            const std::filesystem::path& notes) {
  auto* grid = section.grid;
  auto* about =
      new wxStaticText(body_, wxID_ANY, Tr("PDF files: custom format"));
  about->SetForegroundColour(Colours().muted);
  grid->Add(about);
  grid->AddSpacer(0);
  auto* problem = new wxStaticText(body_, wxID_ANY, "");
  section.shown = [problem] {
    problem->Show(!problem->GetLabel().empty());
  };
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
    Grow();
  };
  const auto row = [&](const wxString& label, wxWindow* control) {
    auto* name = new wxStaticText(body_, wxID_ANY, label);
    grid->Add(name, 0, wxALIGN_CENTER_VERTICAL);
    NameIt(control, name);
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
  // The window stays as it is from a section to another.
  const auto now = section_;
  auto* focused = FindFocus();
  wxSize content;
  for (std::size_t i = 0; i < sections_.size(); ++i) {
    ShowSection(i);
    content.IncTo(body_->GetSizer()->CalcMin());
  }
  ShowSection(now);
  // What is hidden loses it.
  if (focused != nullptr) focused->SetFocus();
  list_->Measure();
  content_ = wxSize();
  FitTo(content);
}

void SettingsDialog::Grow() {
  FitTo(body_->GetSizer()->CalcMin());
}

void SettingsDialog::FitTo(const wxSize& content) {
  content_.IncTo(content);
  // Rows that do not fit on the screen are reached by scrolling.
  const int limit = wxDisplay(this).GetClientArea().height - Px(this, 130);
  const bool scrolls = content_.y > limit;
  body_->SetScrollRate(0, 1);
  body_->SetVirtualSize(content_);
  body_->SetMinSize(
      wxSize(std::max(Px(this, 420), content_.x) + (scrolls ? Px(this, 16) : 0),
             std::min(content_.y, limit)));
  FitDialog(this);
}

}  // namespace mandua::gui
