#include "desktop/about_dialog.h"

#include <wx/button.h>
#include <wx/clipbrd.h>
#include <wx/dcbuffer.h>
#include <wx/dcclient.h>
#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/stattext.h>
#include <wx/utils.h>
#include <wx/version.h>

#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

#include "mandua/about.h"

#include "desktop/language.h"
#include "desktop/logo.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"

namespace mandua::gui {
namespace {

using Rows = std::vector<std::pair<wxString, wxString>>;

Rows Build() {
  const BuildInfo build = AboutBuild();
  return {{Tr("Author"), kAuthor},
          {Tr("Version"), wxString::FromUTF8(build.version)},
          {Tr("Commit"), wxString::FromUTF8(build.commit)},
          {Tr("Build"), wxString::FromUTF8(build.type)},
          {Tr("Compiler"), wxString::FromUTF8(build.compiler)},
          {Tr("System"), wxGetOsDescription()}};
}

Rows Libraries() {
  Rows rows;
  const auto version = wxGetLibraryVersionInfo();
  rows.emplace_back("wxWidgets",
                    wxString::Format("%d.%d.%d", version.GetMajor(),
                                     version.GetMinor(), version.GetMicro()));
#ifdef __WXGTK__
  rows.emplace_back("GTK", wxString::Format("%u.%u.%u", gtk_get_major_version(),
                                            gtk_get_minor_version(),
                                            gtk_get_micro_version()));
#endif
  for (const auto& library : BundledLibraries()) {
    // Only the terminal app uses it.
    if (library.name == "ftxui") continue;
    rows.emplace_back(wxString::FromUTF8(library.name),
                      wxString::FromUTF8(library.version));
  }
  return rows;
}

// Where it is made, which opens the page of the project.
class MadeWithLove : public wxControl {
 public:
  explicit MadeWithLove(wxWindow* parent)
      : wxControl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                  wxBORDER_NONE | wxWANTS_CHARS) {
    const auto made = MadeInParaguay();
    const auto at = made.find(kHeart);
    const auto after = at + std::string_view(kHeart).size();
    parts_ = {wxString::FromUTF8(made.substr(0, at)),
              wxString::FromUTF8(kHeart),
              wxString::FromUTF8(made.substr(after))};
    SetName(wxString::FromUTF8(made));
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetCursor(wxCursor(wxCURSOR_HAND));
    SetToolTip(kProjectAddress);
    wxClientDC dc(this);
    UseScaleOf(dc, this);
    dc.SetFont(UiFont(10));
    const wxSize size = dc.GetTextExtent(parts_[0] + parts_[1] + parts_[2]);
    SetMinSize(size + wxSize(Px(this, 12), Px(this, 8)));
    Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
      Paint();
    });
    Bind(wxEVT_LEFT_UP, [](wxMouseEvent&) {
      wxLaunchDefaultBrowser(kProjectAddress);
    });
    Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& event) {
      const int key = event.GetKeyCode();
      if (key == WXK_RETURN || key == WXK_NUMPAD_ENTER || key == WXK_SPACE) {
        wxLaunchDefaultBrowser(kProjectAddress);
      } else if (key == WXK_TAB) {
        Navigate(event.ShiftDown() ? wxNavigationKeyEvent::IsBackward
                                   : wxNavigationKeyEvent::IsForward);
      } else if (key == WXK_ESCAPE) {
        wxStaticCast(wxGetTopLevelParent(this), wxDialog)
            ->EndModal(wxID_CANCEL);
      } else {
        event.Skip();
      }
    });
    for (const auto& kind : {wxEVT_SET_FOCUS, wxEVT_KILL_FOCUS}) {
      Bind(kind, [this](wxFocusEvent& event) {
        Refresh();
        event.Skip();
      });
    }
  }

 private:
  void Paint() {
    wxAutoBufferedPaintDC dc(this);
    UseScaleOf(dc, this);
    dc.SetBackground(wxBrush(Colours().popup));
    dc.Clear();
    if (HasFocus()) {
      dc.SetPen(wxPen(Colours().accent));
      dc.SetBrush(*wxTRANSPARENT_BRUSH);
      dc.DrawRoundedRectangle(wxPoint(0, 0), GetClientSize(), Px(this, 6));
    }
    dc.SetFont(UiFont(10));
    const wxColour heart(kHeartColour >> 16, kHeartColour >> 8 & 0xFF,
                         kHeartColour & 0xFF);
    int x = Px(this, 6);
    for (const auto& part : parts_) {
      dc.SetTextForeground(&part == &parts_[1] ? heart : Colours().link);
      dc.DrawText(part, x, Px(this, 4));
      x += dc.GetTextExtent(part).x;
    }
  }

  std::array<wxString, 3> parts_;
};

}  // namespace

AboutDialog::AboutDialog(wxWindow* parent)
    : wxDialog(parent, wxID_ANY, Tr("About Mandu'a")) {
  MatchTitleBar(this);
  // Controls created below inherit it.
  SetFont(UiFont(10));
  auto* column = new wxBoxSizer(wxVERTICAL);
  const auto line = [&](wxSizer* sizer, const wxString& text,
                        const wxFont& font, const wxColour& colour, int below) {
    auto* label = new wxStaticText(this, wxID_ANY, text);
    label->SetFont(font);
    label->SetForegroundColour(colour);
    sizer->Add(label, 0, wxBOTTOM, Px(this, below));
  };
  const auto table = [&](const Rows& rows) {
    auto* grid = new wxFlexGridSizer(2, Px(this, 6), Px(this, 24));
    for (const auto& [name, value] : rows) {
      auto* label = new wxStaticText(this, wxID_ANY, name);
      label->SetForegroundColour(Colours().muted);
      label->SetMinSize(wxSize(Px(this, 110), -1));
      grid->Add(label);
      grid->Add(new wxStaticText(this, wxID_ANY, value));
    }
    column->Add(grid, 0, wxBOTTOM, Px(this, 20));
  };
  const Rows build = Build();
  const Rows libraries = Libraries();
  auto* name = new wxBoxSizer(wxVERTICAL);
  line(name, "Mandu'a", UiFont(18, wxFONTWEIGHT_BOLD), Colours().bright, 2);
  line(name, Tr("your second brain"), UiFont(10), Colours().muted, 0);
  auto* heading = new wxBoxSizer(wxHORIZONTAL);
  const int side = Px(this, 56);
  heading->Add(new wxStaticBitmap(this, wxID_ANY,
                                  Logo(side).GetBitmap(wxSize(side, side))),
               0, wxRIGHT | wxALIGN_CENTER_VERTICAL, Px(this, 16));
  heading->Add(name, 0, wxALIGN_CENTER_VERTICAL);
  column->Add(heading, 0, wxBOTTOM, Px(this, 20));
  table(build);
  line(column, Tr("Libraries"), UiFont(10, wxFONTWEIGHT_BOLD), Colours().bright,
       8);
  table(libraries);

  column->Add(new MadeWithLove(this), 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM,
              Px(this, 20));

  auto* copy = new wxButton(this, wxID_ANY, Tr("Copy"));
  copy->Bind(wxEVT_BUTTON, [copy, build, libraries](wxCommandEvent&) {
    wxString text = "Mandu'a\n";
    for (const auto* rows : {&build, &libraries}) {
      for (const auto& [name, value] : *rows) {
        text += name + ": " + value + "\n";
      }
    }
    if (wxTheClipboard->Open()) {
      wxTheClipboard->SetData(new wxTextDataObject(text));
      wxTheClipboard->Close();
      copy->SetLabel(Tr("Copied"));
    }
  });
  auto* close = new wxButton(this, wxID_CANCEL, Tr("Close"));
  close->SetDefault();
  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->AddStretchSpacer(1);
  buttons->Add(copy, 0, wxRIGHT, Px(this, 8));
  buttons->Add(close);
  column->Add(buttons, 0, wxEXPAND);

  auto* margin = new wxBoxSizer(wxVERTICAL);
  margin->Add(column, 1, wxEXPAND | wxALL, Px(this, 24));
  SetSizer(margin);
  FitDialog(this);
  CentreOnParent();
  close->SetFocus();
}

}  // namespace mandua::gui
