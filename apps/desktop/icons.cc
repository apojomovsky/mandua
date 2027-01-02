#include "desktop/icons.h"

#include <wx/bmpbndl.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include <cmath>
#include <map>
#include <string>
#include <tuple>
#include <utility>

#include "desktop/names.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

// From Lucide 1.96.0, on a grid of 24 units; see licences/lucide.
const char* Shapes(Icon icon) {
  switch (icon) {
    case Icon::kPanelLeft:
      return R"(<rect width="18" height="18" x="3" y="3" rx="2"/>)"
             R"(<path d="M9 3v18"/>)";
    case Icon::kPanelRight:
      return R"(<rect width="18" height="18" x="3" y="3" rx="2"/>)"
             R"(<path d="M15 3v18"/>)";
    case Icon::kFolderPlus:
      return R"(<path d="M12 10v6"/>)"
             R"(<path d="M9 13h6"/>)"
             R"(<path d="M20 20a2 2 0 0 0 2-2V8a2 2 0 0 0-2-2h-7.9a2 2 0 0 )"
             R"(1-1.69-.9L9.6 3.9A2 2 0 0 0 7.93 3H4a2 2 0 0 0-2 2v13a2 2 0 0 )"
             R"(0 2 2Z"/>)";
    case Icon::kFilePlus:
      return R"(<path d="M6 22a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h8a2.4 2.4 0 0 1 )"
             R"(1.704.706l3.588 3.588A2.4 2.4 0 0 1 20 8v12a2 2 0 0 1-2 2z"/>)"
             R"(<path d="M14 2v5a1 1 0 0 0 1 1h5"/>)"
             R"(<path d="M9 15h6"/>)"
             R"(<path d="M12 18v-6"/>)";
    case Icon::kBook:
      return R"(<path d="M12 5v16"/>)"
             R"(<path d="M20.001 19A2 2 0 0 0 22 17V5a2 2 0 0 0-1.999-2L16 )"
             R"(3.002A5 5 0 0 0 12 5a5 5 0 0 0-4-2H4a2 2 0 0 0-2 2v12a2 2 0 0 )"
             R"(0 1.999 2H8a5 5 0 0 1 4 2 5 5 0 0 1 4-2z"/>)";
    case Icon::kColumns:
      return R"(<rect width="18" height="18" x="3" y="3" rx="2"/>)"
             R"(<path d="M12 3v18"/>)";
    case Icon::kSettings:
      return R"(<path d="M9.671 4.136a2.34 2.34 0 0 1 4.659 0 2.34 2.34 0 0 0 )"
             R"(3.319 1.915 2.34 2.34 0 0 1 2.33 4.033 2.34 2.34 0 0 0 0 )"
             R"(3.831 2.34 2.34 0 0 1-2.33 4.033 2.34 2.34 0 0 0-3.319 1.915 )"
             R"(2.34 2.34 0 0 1-4.659 0 2.34 2.34 0 0 0-3.32-1.915 2.34 2.34 )"
             R"(0 0 1-2.33-4.033 2.34 2.34 0 0 0 0-3.831A2.34 2.34 0 0 1 6.35 )"
             R"(6.051a2.34 2.34 0 0 0 3.319-1.915"/>)"
             R"(<circle cx="12" cy="12" r="3"/>)";
    case Icon::kCalendar:
      return R"(<path d="M8 2v3"/>)"
             R"(<path d="M16 2v3"/>)"
             R"(<rect x="3" y="3" width="18" height="18" rx="2"/>)"
             R"(<path d="M3 9h18"/>)";
    case Icon::kTable:
      return R"(<rect x="3" y="3" width="18" height="18" rx="2"/>)"
             R"(<path d="M3 9h18"/>)"
             R"(<path d="M3 15h18"/>)"
             R"(<path d="M12 9v12"/>)";
    case Icon::kAttach:
      return R"(<path d="M20 11.5l-8.2 8.2a5 5 0 0 1-7.1-7.1l8.6-8.6a3.4 3.4 )"
             R"(0 0 1 4.8 4.8l-8.6 8.6a1.7 1.7 0 0 1-2.4-2.4l7.8-7.8"/>)";
    case Icon::kCalendarCheck:
      return R"(<path d="M8 2v3"/>)"
             R"(<path d="M16 2v3"/>)"
             R"(<rect x="3" y="3" width="18" height="18" rx="2"/>)"
             R"(<path d="M3 9h18"/>)"
             R"(<path d="m9 15 2 2 4-4"/>)";
    case Icon::kBullets:
      return R"(<path d="M3 5h.01"/>)"
             R"(<path d="M3 12h.01"/>)"
             R"(<path d="M3 19h.01"/>)"
             R"(<path d="M8 5h13"/>)"
             R"(<path d="M8 12h13"/>)"
             R"(<path d="M8 19h13"/>)";
    case Icon::kNumbers:
      return R"(<path d="M11 5h10"/>)"
             R"(<path d="M11 12h10"/>)"
             R"(<path d="M11 19h10"/>)"
             R"(<path d="M4 4h1v5"/>)"
             R"(<path d="M4 9h2"/>)"
             R"(<path d="M6.5 20H3.4c0-1 2.6-1.925 2.6-3.5a1.5 1.5 0 0 )"
             R"(0-2.6-1.02"/>)";
    case Icon::kTasks:
      return R"(<rect width="18" height="18" x="3" y="3" rx="2"/>)"
             R"(<path d="m16 9-5.5 5.5L8 12"/>)";
    case Icon::kQuote:
      return R"(<path d="M17 5H3"/>)"
             R"(<path d="M21 12H8"/>)"
             R"(<path d="M21 19H8"/>)"
             R"(<path d="M3 12v7"/>)";
    case Icon::kCode:
      return R"(<path d="m16 18 6-6-6-6"/>)"
             R"(<path d="m8 6-6 6 6 6"/>)";
    case Icon::kLink:
      return R"(<path d="m11 6 1.5-1.5a5 5 0 0 1 8.415 3.51A5 5 0 0 1 19.5 )"
             R"(11.5L18 13"/>)"
             R"(<path d="m13 18-1.5 1.5a5 5 0 0 1-8.415-3.51A5 5 0 0 1 4.5 )"
             R"(12.5L6 11"/>)"
             R"(<path d="m9 15 6-6"/>)";
    case Icon::kBold:
      return R"(<path d="M6 12h9a4 4 0 0 1 0 8H7a1 1 0 0 1-1-1V5a1 1 0 0 1 )"
             R"(1-1h7a4 4 0 0 1 0 8"/>)";
    case Icon::kItalic:
      return R"(<line x1="19" x2="10" y1="4" y2="4"/>)"
             R"(<line x1="14" x2="5" y1="20" y2="20"/>)"
             R"(<line x1="15" x2="9" y1="4" y2="20"/>)";
    case Icon::kUp:
      return R"(<path d="m18 15-6-6-6 6"/>)";
    case Icon::kDown:
      return R"(<path d="m6 9 6 6 6-6"/>)";
    case Icon::kRight:
      return R"(<path d="m9 18 6-6-6-6"/>)";
    case Icon::kLeft:
      return R"(<path d="m15 18-6-6 6-6"/>)";
    case Icon::kClose:
      return R"(<path d="M18 6 6 18"/>)"
             R"(<path d="m6 6 12 12"/>)";
    case Icon::kMinimize:
      return R"(<path d="M5 12h14"/>)";
    case Icon::kMaximize:
      return R"(<rect width="18" height="18" x="3" y="3" rx="2"/>)";
    case Icon::kRestore:
      return R"(<rect width="14" height="14" x="8" y="8" rx="2" ry="2"/>)"
             R"(<path d="M4 16c-1.1 0-2-.9-2-2V4c0-1.1.9-2 2-2h10c1.1 0 2 .9 )"
             R"(2 2"/>)";
    case Icon::kHome:
      return R"(<path d="M15 21v-8a1 1 0 0 0-1-1h-4a1 1 0 0 0-1 1v8"/>)"
             R"(<path d="M3 10a2 2 0 0 1 .709-1.528l7-6a2 2 0 0 1 2.582 )"
             R"(0l7 6A2 2 0 0 1 21 10v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>)";
    case Icon::kFile:
      return R"(<path d="M6 22a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h8a2.4 2.4 0 0 1 )"
             R"(1.704.706l3.588 3.588A2.4 2.4 0 0 1 20 8v12a2 2 0 0 1-2 2z"/>)"
             R"(<path d="M14 2v5a1 1 0 0 0 1 1h5"/>)"
             R"(<path d="M10 9H8"/>)"
             R"(<path d="M16 13H8"/>)"
             R"(<path d="M16 17H8"/>)";
    case Icon::kFolder:
      return R"(<path d="M20 20a2 2 0 0 0 2-2V8a2 2 0 0 0-2-2h-7.9a2 2 0 0 )"
             R"(1-1.69-.9L9.6 3.9A2 2 0 0 0 7.93 3H4a2 2 0 0 0-2 2v13a2 2 0 )"
             R"(0 0 2 2Z"/>)";
    case Icon::kFolderOpen:
      return R"(<path d="m6 14 1.5-2.9A2 2 0 0 1 9.24 10H20a2 2 0 0 1 1.94 )"
             R"(2.5l-1.54 6a2 2 0 0 1-1.95 1.5H4a2 2 0 0 1-2-2V5a2 2 0 0 1 )"
             R"(2-2h3.9a2 2 0 0 1 1.69.9l.81 1.2a2 2 0 0 0 1.67.9H18a2 2 0 )"
             R"(0 1 2 2v2"/>)";
    case Icon::kTrash:
      return R"(<path d="M10 11v6"/>)"
             R"(<path d="M14 11v6"/>)"
             R"(<path d="M19 6v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V6"/>)"
             R"(<path d="M3 6h18"/>)"
             R"(<path d="M8 6V4a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2v2"/>)";
    case Icon::kTrashEmpty:
      return R"(<path d="M19 6v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V6"/>)"
             R"(<path d="M3 6h18"/>)"
             R"(<path d="M8 6V4a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2v2"/>)";
    case Icon::kSort:
      return R"(<path d="m3 16 4 4 4-4"/>)"
             R"(<path d="M7 20V4"/>)"
             R"(<path d="M11 4h10"/>)"
             R"(<path d="M11 8h7"/>)"
             R"(<path d="M11 12h4"/>)";
    case Icon::kPicture:
      return R"(<rect width="18" height="18" x="3" y="3" rx="2" ry="2"/>)"
             R"(<circle cx="9" cy="9" r="2"/>)"
             R"(<path d="m21 15-3.086-3.086a2 2 0 0 0-2.828 0L6 21"/>)";
    case Icon::kInbox:
      return R"(<polyline points="22 12 16 12 14 15 10 15 8 12 2 12"/>)"
             R"(<path d="M5.45 5.11 2 12v6a2 2 0 0 0 2 2h16a2 2 0 0 0 )"
             R"(2-2v-6l-3.45-6.89A2 2 0 0 0 16.76 4H7.24a2 2 0 0 0-1.79 )"
             R"(1.11z"/>)";
    case Icon::kPlus:
      return R"(<path d="M5 12h14"/>)"
             R"(<path d="M12 5v14"/>)";
    case Icon::kComputer:
      return R"(<rect x="4" y="4" width="16" height="11.5" rx="2"/>)"
             R"(<path d="M2 19.5h20"/>)";
    case Icon::kPhone:
      return R"(<rect x="6" y="2" width="12" height="20" rx="2" ry="2"/>)"
             R"(<path d="M12 18h.01"/>)";
    case Icon::kTablet:
      return R"(<rect x="2" y="4" width="20" height="16" rx="2" ry="2"/>)"
             R"(<path d="M18 12h.01"/>)";
  }
  return "";
}

wxBitmap Draw(Icon icon, const wxColour& colour, int pixels) {
  const std::string picture =
      R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" )"
      R"(viewBox="0 0 24 24" fill="none" stroke-width="2" )"
      R"(stroke-linecap="round" stroke-linejoin="round" stroke=")" +
      colour.GetAsString(wxC2S_HTML_SYNTAX).utf8_string() + R"(">)" +
      Shapes(icon) + "</svg>";
  const wxSize size(pixels, pixels);
  return wxBitmapBundle::FromSVG(picture.c_str(), size).GetBitmap(size);
}

}  // namespace

wxBitmap IconPicture(const wxWindow* window, Icon icon, const wxColour& colour,
                     int size) {
  using Key = std::tuple<Icon, wxUint32, int>;
  // Never destroyed, as pictures cannot outlive the connection to the screen.
  static auto& pictures = *new std::map<Key, wxBitmap>;
  // As many pixels as the screen has there, so that it stays sharp.
  const double scale = window->GetContentScaleFactor();
  const int pixels = static_cast<int>(std::lround(Px(window, size) * scale));
  wxBitmap& picture = pictures[{icon, colour.GetRGB(), pixels}];
  if (!picture.IsOk()) picture = Draw(icon, colour, pixels);
  wxBitmap sharp = picture;
  if (scale != sharp.GetScaleFactor()) sharp.SetScaleFactor(scale);
  return sharp;
}

void DrawIcon(wxDC& dc, const wxWindow* window, Icon icon, const wxRect& area,
              const wxColour& colour, int size) {
  const int side = Px(window, size);
  dc.DrawBitmap(IconPicture(window, icon, colour, size),
                area.x + (area.width - side) / 2,
                area.y + (area.height - side) / 2, /*useMask=*/true);
}

IconButton::IconButton(wxWindow* parent, Icon icon, const wxString& hint,
                       std::function<void()> action)
    : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
               wxBORDER_NONE),
      icon_(icon),
      action_(std::move(action)) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  SetToolTip(hint);
  NameIt(this, hint);
  // GTK would stop at it.
  SetCanFocus(false);
  SetCursor(wxCursor(wxCURSOR_HAND));
  Restyle();
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent&) {
    hovered_ = true;
    Refresh();
  });
  Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) {
    hovered_ = false;
    Refresh();
  });
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent&) {
    action_();
  });
}

void IconButton::Restyle() {
  SetMinSize(wxSize(Px(this, 28), Px(this, 28)));
  Refresh();
}

void IconButton::SetHint(const wxString& hint) {
  if (GetToolTipText() == hint) return;
  SetToolTip(hint);
  NameIt(this, hint);
}

void IconButton::SetIcon(Icon icon) {
  if (icon_ == icon) return;
  icon_ = icon;
  Refresh();
}

void IconButton::SetOn(bool on) {
  if (on_ == on) return;
  on_ = on;
  Refresh();
}

void IconButton::Paint() {
  wxAutoBufferedPaintDC buffer(this);
  UseScaleOf(buffer, this);
  const Theme& colours = Colours();
  buffer.SetBackground(wxBrush(colours.*ground_));
  buffer.Clear();
  wxGCDC dc(buffer);
  const wxRect area = GetClientRect();
  if (hovered_ || on_) {
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(colours.raised));
    dc.DrawRoundedRectangle(area, Px(this, 6));
  }
  DrawIcon(dc, this, icon_, area,
           hovered_ || on_ ? colours.bright : colours.muted);
}

}  // namespace mandua::gui
