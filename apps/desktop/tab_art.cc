#include "desktop/tab_art.h"

#include <wx/aui/framemanager.h>
#include <wx/control.h>
#include <wx/dc.h>

#include <algorithm>
#include <utility>

#include "desktop/theme.h"

namespace mandua::gui {
namespace {

void Fill(wxDC& dc, const wxRect& area, const wxColour& colour) {
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(wxBrush(colour));
  dc.DrawRectangle(area);
}

}  // namespace

TabArt::TabArt(State state) : state_(std::move(state)) {}

wxAuiTabArt* TabArt::Clone() {
  return new TabArt(state_);
}

void TabArt::DrawBorder(wxDC&, wxWindow*, const wxRect&) {}

int TabArt::GetBorderWidth(wxWindow*) {
  return 0;
}

int TabArt::GetIndentSize() {
  return 0;
}

void TabArt::DrawBackground(wxDC& dc, wxWindow*, const wxRect& area) {
  Fill(dc, area, Colours().sidebar);
  Fill(dc, wxRect(area.x, area.GetBottom(), area.width, 1), Colours().border);
}

wxSize TabArt::GetTabSize(wxDC& dc, wxWindow* window, const wxString& caption,
                          const wxBitmapBundle&, bool, int, int* extent) {
  dc.SetFont(UiFont(10));
  const int text = dc.GetTextExtent(caption).GetWidth();
  const int width =
      std::clamp(text + Px(window, 56), Px(window, 110), Px(window, 240));
  if (extent != nullptr) *extent = width;
  return wxSize(width, Px(window, 36));
}

void TabArt::DrawTab(wxDC& dc, wxWindow* window, const wxAuiNotebookPage& page,
                     const wxRect& area, int close_state, wxRect* tab_area,
                     wxRect* close_area, int* extent) {
  const Theme& colours = Colours();
  const TabState state = state_(page.window);
  const wxSize size = GetTabSize(dc, window, page.caption, wxBitmapBundle(),
                                 page.active, close_state, extent);
  const wxRect tab(area.x, area.y, size.x, area.height);
  Fill(dc, tab, page.active ? colours.surface : colours.sidebar);
  Fill(dc, wxRect(tab.GetRight(), tab.y, 1, tab.height), colours.border);
  if (page.active) {
    Fill(dc, wxRect(tab.x, tab.y, tab.width, Px(window, 2)),
         state.focused ? colours.accent : colours.border);
  } else {
    Fill(dc, wxRect(tab.x, tab.GetBottom(), tab.width, 1), colours.border);
  }

  wxFont font = UiFont(10);
  if (state.preview) font.SetStyle(wxFONTSTYLE_ITALIC);
  dc.SetFont(font);
  const wxColour text = page.active ? colours.bright : colours.muted;
  dc.SetTextForeground(text);
  dc.DrawText(wxControl::Ellipsize(page.caption, dc, wxELLIPSIZE_END,
                                   tab.width - Px(window, 48)),
              tab.x + Px(window, 14),
              tab.y + (tab.height - dc.GetCharHeight()) / 2);

  const int box = Px(window, 20);
  const wxRect close(tab.GetRight() - box - Px(window, 8),
                     tab.y + (tab.height - box) / 2, box, box);
  const bool hovered = close_state == wxAUI_BUTTON_STATE_HOVER ||
                       close_state == wxAUI_BUTTON_STATE_PRESSED;
  const wxPoint middle(close.x + box / 2, close.y + box / 2);
  if (hovered) {
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(colours.selection));
    dc.DrawRoundedRectangle(close, Px(window, 4));
  }
  if (state.dirty && !hovered) {
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(colours.accent));
    dc.DrawCircle(middle, Px(window, 4));
  } else if (close_state != wxAUI_BUTTON_STATE_HIDDEN) {
    const int arm = Px(window, 4);
    dc.SetPen(wxPen(hovered ? colours.bright : colours.muted, 1));
    dc.DrawLine(middle.x - arm, middle.y - arm, middle.x + arm + 1,
                middle.y + arm + 1);
    dc.DrawLine(middle.x - arm, middle.y + arm, middle.x + arm + 1,
                middle.y - arm - 1);
  }
  if (tab_area != nullptr) *tab_area = tab;
  if (close_area != nullptr) *close_area = close;
}

// The arrows at the ends of the tabs, there only when some are hidden.
void TabArt::DrawButton(wxDC& dc, wxWindow* window, const wxRect& area,
                        int button, int state, int orientation,
                        wxRect* button_area) {
  const Theme& colours = Colours();
  const int width = Px(window, 24);
  const wxRect place(
      orientation == wxLEFT ? area.x : area.GetRight() - width + 1, area.y,
      width, area.height);
  Fill(dc, place, colours.sidebar);
  Fill(dc, wxRect(place.x, place.GetBottom(), width, 1), colours.border);
  const bool off = (state & wxAUI_BUTTON_STATE_DISABLED) != 0;
  const bool hovered =
      (state & (wxAUI_BUTTON_STATE_HOVER | wxAUI_BUTTON_STATE_PRESSED)) != 0;
  dc.SetPen(wxPen(off       ? colours.border
                  : hovered ? colours.bright
                            : colours.muted,
                  std::max(1, Px(window, 2))));
  const int arm = Px(window, 4);
  const int middle = place.y + place.height / 2;
  const int tip = button == wxAUI_BUTTON_LEFT ? -arm / 2 : arm / 2;
  const int centre = place.x + width / 2;
  dc.DrawLine(centre - tip, middle - arm, centre + tip, middle);
  dc.DrawLine(centre + tip, middle, centre - tip, middle + arm);
  if (button_area != nullptr) *button_area = place;
}

}  // namespace mandua::gui
