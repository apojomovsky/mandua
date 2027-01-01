#include "desktop/welcome_panel.h"

#include <wx/button.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/wrapsizer.h>
#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif
#ifdef __WXMSW__
#include "desktop/controls_windows.h"
#endif

#include <algorithm>
#include <utility>

#include "desktop/icons.h"
#include "desktop/language.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

constexpr int kPadding = 24;
constexpr int kPictureWidth = 150;

// This computer, with the border that tells it from other devices.
void PaintPicture(wxWindow* window) {
  wxAutoBufferedPaintDC buffer(window);
  UseScaleOf(buffer, window);
  const Theme& colours = Colours();
  buffer.SetBackground(wxBrush(colours.raised));
  buffer.Clear();
  wxGCDC dc(buffer);
  const int width = window->GetClientSize().GetWidth();
  const int side = Px(window, 56);
  const wxRect box((width - side) / 2, 1, side, side);
  dc.SetBrush(wxBrush(colours.surface));
  dc.SetPen(wxPen(colours.accent, std::max(1, Px(window, 2))));
  dc.DrawRoundedRectangle(box, Px(window, 14));
  DrawIcon(dc, window, Icon::kComputer, box, colours.bright, 28);
  int top = box.GetBottom() + Px(window, 10);
  const auto line = [&](const wxString& text, const wxFont& font,
                        const wxColour& colour) {
    dc.SetFont(font);
    dc.SetTextForeground(colour);
    dc.DrawText(text, (width - dc.GetTextExtent(text).x) / 2, top);
    top += dc.GetCharHeight() + Px(window, 2);
  };
  line(Tr("This computer"), UiFont(10.5, wxFONTWEIGHT_BOLD), colours.bright);
  line(Tr("Everything is here"), UiFont(9.5), colours.muted);
}

}  // namespace

WelcomePanel::WelcomePanel(wxWindow* parent, Handlers handlers)
    : wxPanel(parent),
      title_(new wxStaticText(this, wxID_ANY, "")),
      body_(new wxStaticText(this, wxID_ANY, "")),
      choice_(new wxStaticText(this, wxID_ANY, "")),
      about_(new wxStaticText(this, wxID_ANY, "")),
      picture_(new wxWindow(this, wxID_ANY)),
      start_(new wxButton(this, wxID_ANY, Tr("Start Here"))),
      phone_(new wxButton(this, wxID_ANY, Tr("Use It with My Phone..."))),
      column_(new wxBoxSizer(wxVERTICAL)) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  picture_->SetBackgroundStyle(wxBG_STYLE_PAINT);
  picture_->Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    PaintPicture(picture_);
  });
  // The panel may go away with what a button does.
  const auto run = [this](wxButton* button, std::function<void()> action) {
    button->Bind(wxEVT_BUTTON,
                 [this, action = std::move(action)](wxCommandEvent&) {
                   CallAfter(action);
                 });
  };
  run(start_, std::move(handlers.start));
  run(phone_, std::move(handlers.phone));
#ifdef __WXGTK__
  gtk_style_context_add_class(gtk_widget_get_style_context(start_->GetHandle()),
                              "suggested-action");
#elif defined(__WXMSW__)
  start_->SetName(kMainButton);
#endif
  const auto link = [&](const wxString& text, std::function<void()> action) {
    auto* button = new wxButton(this, wxID_ANY, text);
    run(button, std::move(action));
    links_.push_back(button);
  };
  link(Tr("I already have a folder of notes..."), std::move(handlers.folder));
  link(Tr("I already use Mandu'a somewhere else..."),
       std::move(handlers.connect));

  auto* words = new wxBoxSizer(wxVERTICAL);
  words->Add(choice_);
  words->Add(about_, 0, wxTOP, Px(this, 4));
  auto* begin = new wxWrapSizer(wxHORIZONTAL, 0);
  for (auto* button : {start_, phone_}) {
    begin->Add(button, 0, wxRIGHT | wxTOP, Px(this, 10));
  }
  words->Add(begin, 0, wxEXPAND | wxTOP, Px(this, 4));
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(picture_, 0, wxRIGHT, Px(this, kPadding));
  row->Add(words, 1);
  auto* others = new wxWrapSizer(wxHORIZONTAL, 0);
  for (auto* button : links_) {
    others->Add(button, 0, wxRIGHT | wxTOP, Px(this, 10));
  }
  column_->Add(title_);
  column_->Add(body_, 0, wxTOP, Px(this, 6));
  column_->Add(row, 0, wxEXPAND | wxTOP, Px(this, kPadding));
  column_->Add(others, 0, wxEXPAND | wxTOP, Px(this, 14));
  auto* outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(column_, 1, wxEXPAND | wxALL, Px(this, kPadding));
  SetSizer(outer);
}

int WelcomePanel::Fit(int width) {
  const Theme& colours = Colours();
  SetBackgroundColour(colours.raised);
  const int room = std::max(Px(this, 200), width - 2 * Px(this, kPadding));
  const auto say = [this](wxStaticText* label, const wxString& text,
                          const wxFont& font, const wxColour& colour,
                          int widest) {
    label->SetFont(font);
    label->SetForegroundColour(colour);
    label->SetBackgroundColour(GetBackgroundColour());
    label->SetLabelText(text);
    label->Wrap(widest);
  };
  say(title_, Tr("Your notes and tasks live with you"),
      UiFont(15, wxFONTWEIGHT_BOLD), colours.bright, room);
  say(body_,
      Tr("There is no account, and nothing is sent to us. Notes are ordinary "
         "files in a folder of this computer."),
      UiFont(11), colours.text, room);
  const int beside = room - Px(this, kPictureWidth) - Px(this, kPadding);
  say(choice_, Tr("Use it on this computer"), UiFont(12, wxFONTWEIGHT_BOLD),
      colours.bright, beside);
  say(about_,
      Tr("Your notes stay here and go nowhere else. You can connect another "
         "device any day."),
      UiFont(11), colours.text, beside);
  picture_->SetMinSize(wxSize(Px(this, kPictureWidth), Px(this, 112)));
  start_->SetFont(UiFont(11, wxFONTWEIGHT_BOLD));
  phone_->SetFont(UiFont(11));
  for (auto* button : links_) button->SetFont(UiFont(10.5));
  // How many rows the last buttons take depends on the width.
  SetSize(width, GetSize().GetHeight());
  Layout();
  Refresh();
  return GetSizer()->GetMinSize().GetHeight();
}

void WelcomePanel::Paint() {
  wxAutoBufferedPaintDC buffer(this);
  UseScaleOf(buffer, this);
  const Theme& colours = Colours();
  buffer.SetBackground(wxBrush(colours.surface));
  buffer.Clear();
  wxGCDC dc(buffer);
  dc.SetBrush(wxBrush(colours.raised));
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.DrawRoundedRectangle(GetClientRect(), Px(this, 14));
}

}  // namespace mandua::gui
