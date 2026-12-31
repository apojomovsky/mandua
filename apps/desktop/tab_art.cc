#include "desktop/tab_art.h"

#include <wx/aui/auibook.h>
#include <wx/aui/framemanager.h>
#include <wx/control.h>
#include <wx/dc.h>

#include <algorithm>
#include <utility>

#include "desktop/icons.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

void Fill(wxDC& dc, const wxRect& area, const wxColour& colour) {
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(wxBrush(colour));
  dc.DrawRectangle(area);
}

}  // namespace

TabArt::TabArt(State state, Place place)
    : state_(std::move(state)), place_(std::move(place)) {}

wxAuiTabArt* TabArt::Clone() {
  return new TabArt(state_, place_);
}

void TabArt::DrawBorder(wxDC&, wxWindow*, const wxRect&) {}

int TabArt::GetBorderWidth(wxWindow*) {
  return 0;
}

int TabArt::GetIndentSize() {
  return 0;
}

void TabArt::DrawBackground(wxDC& dc, wxWindow*, const wxRect& area) {
  Fill(dc, area, Colours().surface);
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
  const wxRect home(area.x, area.y, size.x, area.height);
  wxRect tab = home;
  tab.x = place_(page.window, home.x);
  Fill(dc, tab, colours.surface);
  if (page.active) {
    wxRect pill = tab;
    pill.Deflate(Px(window, 2), Px(window, 4));
    dc.SetBrush(wxBrush(colours.raised));
    // The arrows change of tab.
    if (window->HasFocus()) dc.SetPen(wxPen(colours.accent));
    dc.DrawRoundedRectangle(pill, Px(window, 8));
    dc.SetPen(*wxTRANSPARENT_PEN);
    if (state.focused) {
      Fill(dc,
           wxRect(tab.x + Px(window, 14), pill.GetBottom() - Px(window, 2) + 1,
                  tab.width - 2 * Px(window, 14), Px(window, 2)),
           colours.accent);
    }
  }

  wxFont font = UiFont(10);
  if (state.preview) font.SetStyle(wxFONTSTYLE_ITALIC);
  dc.SetFont(font);
  const wxColour text = page.active ? colours.bright : colours.muted;
  dc.SetTextForeground(text);
  dc.DrawText(wxControl::Ellipsize(page.caption, dc, wxELLIPSIZE_MIDDLE,
                                   tab.width - Px(window, 48)),
              tab.x + Px(window, 14),
              tab.y + (tab.height - dc.GetCharHeight()) / 2);

  const int box = Px(window, 20);
  wxRect close(tab.GetRight() - box - Px(window, 8),
               tab.y + (tab.height - box) / 2, box, box);
  const bool hovered = close_state == wxAUI_BUTTON_STATE_HOVER ||
                       close_state == wxAUI_BUTTON_STATE_PRESSED;
  const wxPoint middle(close.x + box / 2, close.y + box / 2);
  if (hovered) {
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(colours.outline));
    dc.DrawRoundedRectangle(close, Px(window, 4));
  }
  if (state.dirty && !hovered) {
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(colours.accent));
    dc.DrawCircle(middle, Px(window, 4));
  } else if (page.active || hovered) {
    DrawIcon(dc, window, Icon::kClose, close,
             hovered ? colours.bright : colours.muted, 14);
  }
  if (tab_area != nullptr) *tab_area = home;
  // Clicks are for where it is going.
  close.x += home.x - tab.x;
  if (close_area != nullptr) *close_area = close;
}

// The arrows are there only when some tabs are hidden.
void TabArt::DrawButton(wxDC& dc, wxWindow* window, const wxRect& area,
                        int button, int state, int orientation,
                        wxRect* button_area) {
  const Theme& colours = Colours();
  const bool arrow =
      button == wxAUI_BUTTON_LEFT || button == wxAUI_BUTTON_RIGHT;
  const int width = Px(window, arrow ? 24 : 32);
  const wxRect place(
      orientation == wxLEFT ? area.x : area.GetRight() - width + 1, area.y,
      width, area.height);
  Fill(dc, place, colours.surface);
  const bool off = (state & wxAUI_BUTTON_STATE_DISABLED) != 0;
  const bool hovered =
      (state & (wxAUI_BUTTON_STATE_HOVER | wxAUI_BUTTON_STATE_PRESSED)) != 0;
  // The buttons are drawn before the tabs, so what these say would be late.
  const auto* tabs = dynamic_cast<const wxAuiTabCtrl*>(window);
  const wxWindow* page =
      tabs != nullptr ? tabs->GetWindowFromIdx(
                            static_cast<std::size_t>(tabs->GetActivePage()))
                      : nullptr;
  const bool on = !arrow && page != nullptr && button == state_(page).view;
  if (on || (hovered && !arrow)) {
    dc.SetBrush(wxBrush(colours.raised));
    dc.DrawRoundedRectangle(wxRect(place).Deflate(Px(window, 2), Px(window, 4)),
                            Px(window, 6));
  }
  const Icon icon = button == wxAUI_BUTTON_LEFT    ? Icon::kLeft
                    : button == wxAUI_BUTTON_RIGHT ? Icon::kRight
                    : button == kPreview           ? Icon::kBook
                                                   : Icon::kColumns;
  DrawIcon(dc, window, icon, place,
           off             ? colours.outline
           : hovered || on ? colours.bright
                           : colours.muted);
  if (button_area != nullptr) *button_area = place;
}

}  // namespace mandua::gui
