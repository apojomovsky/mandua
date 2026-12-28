#include "desktop/device_rows.h"

#include <wx/control.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include "desktop/icons.h"
#include "desktop/language.h"
#include "desktop/theme.h"

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

namespace mandua::gui {
namespace {

constexpr int kRowHeight = 56;
constexpr int kIconSize = 20;

Icon IconOf(DeviceForm form) {
  switch (form) {
    case DeviceForm::kPhone:
      return Icon::kPhone;
    case DeviceForm::kTablet:
      return Icon::kTablet;
    case DeviceForm::kComputer:
      break;
  }
  return Icon::kComputer;
}

}  // namespace

DeviceRows::DeviceRows(wxWindow* parent,
                       std::function<void(const sync::Device&)> rename)
    : wxScrolledCanvas(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                       wxVSCROLL | wxBORDER_NONE | wxWANTS_CHARS),
      rename_(std::move(rename)) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  SetFont(UiFont(10));
  // The line around it stays where it is, so nothing is moved on the screen.
  EnableScrolling(false, false);
  SetScrollRate(0, Px(this, kRowHeight / 4));
#ifdef __WXGTK__
  // One that hides would not tell that there is more.
  gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(m_widget),
                                            FALSE);
#endif
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  Bind(wxEVT_KEY_DOWN, &DeviceRows::HandleKey, this);
  const auto repaint = [this](wxFocusEvent& event) {
    Refresh();
    event.Skip();
  };
  Bind(wxEVT_SET_FOCUS, repaint);
  Bind(wxEVT_KILL_FOCUS, repaint);
  Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
    Point(event.GetPosition());
  });
  Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) {
    Point(wxPoint(-1, -1));
  });
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
    SetFocus();
    Select(RowAt(event.GetY()));
  });
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
    Point(event.GetPosition());
    if (pointed_ >= 0 && pointed_ == selected_) Rename(pointed_);
  });
  Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent& event) {
    Rename(RowAt(event.GetY()));
  });
}

void DeviceRows::Show(std::vector<sync::Device> devices, bool can_rename) {
  const auto chosen = selected_ < static_cast<int>(devices_.size())
                          ? devices_[static_cast<std::size_t>(selected_)].id
                          : std::string();
  devices_ = std::move(devices);
  can_rename_ = can_rename;
  const auto at = std::find_if(devices_.begin(), devices_.end(),
                               [&chosen](const sync::Device& device) {
                                 return device.id == chosen;
                               });
  selected_ =
      at == devices_.end() ? 0 : static_cast<int>(at - devices_.begin());
  pointed_ = -1;
  SetCursor(wxNullCursor);
  SetVirtualSize(-1, HeightOf(static_cast<double>(devices_.size())));
  Refresh();
}

int DeviceRows::HeightOf(double count) const {
  return static_cast<int>(std::lround(count * Px(this, kRowHeight))) + 2;
}

wxRect DeviceRows::RowArea(int row) const {
  const int height = Px(this, kRowHeight);
  int unit = 0;
  GetScrollPixelsPerUnit(nullptr, &unit);
  return {1, 1 + row * height - GetViewStart().y * unit,
          GetClientSize().GetWidth() - 2, height};
}

int DeviceRows::RowAt(int y) const {
  for (int row = 0; row < static_cast<int>(devices_.size()); ++row) {
    const auto area = RowArea(row);
    if (y >= area.y && y < area.y + area.height) return row;
  }
  return -1;
}

wxRect DeviceRows::Button(const wxRect& row) const {
  const int width = GetTextExtent(Tr("Rename...")).GetWidth() + Px(this, 24);
  const int height = Px(this, 32);
  return {row.GetRight() - Px(this, 10) - width,
          row.y + (row.height - height) / 2, width, height};
}

void DeviceRows::Point(const wxPoint& at) {
  int row = RowAt(at.y);
  if (row >= 0 && (!can_rename_ || !Button(RowArea(row)).Contains(at))) {
    row = -1;
  }
  if (row == pointed_) return;
  pointed_ = row;
  SetCursor(row < 0 ? wxNullCursor : wxCursor(wxCURSOR_HAND));
  Refresh();
}

void DeviceRows::Select(int row) {
  if (row < 0 || row >= static_cast<int>(devices_.size())) return;
  selected_ = row;
  int unit = 0;
  GetScrollPixelsPerUnit(nullptr, &unit);
  const auto area = RowArea(row);
  const int below = area.GetBottom() + 1 - GetClientSize().GetHeight();
  if (area.y < 0) {
    Scroll(-1, row * Px(this, kRowHeight) / unit);
  } else if (below > 0) {
    Scroll(-1, GetViewStart().y + (below + unit - 1) / unit);
  }
  Refresh();
}

void DeviceRows::Rename(int row) {
  if (!can_rename_ || row < 0 || row >= static_cast<int>(devices_.size())) {
    return;
  }
  // A copy, as the list may change meanwhile.
  const auto device = devices_[static_cast<std::size_t>(row)];
  rename_(device);
}

void DeviceRows::HandleKey(wxKeyEvent& event) {
  const int last = static_cast<int>(devices_.size()) - 1;
  if (event.HasAnyModifiers() && event.GetKeyCode() != WXK_TAB) {
    return event.Skip();
  }
  switch (event.GetKeyCode()) {
    case WXK_UP:
    case 'K':
      return Select(std::max(selected_ - 1, 0));
    case WXK_DOWN:
    case 'J':
      return Select(std::min(selected_ + 1, last));
    case WXK_HOME:
      return Select(0);
    case WXK_END:
      return Select(last);
    case WXK_RETURN:
    case WXK_NUMPAD_ENTER:
    case WXK_F2:
    case 'R':
      return Rename(selected_);
    case WXK_TAB:
      Navigate(event.ShiftDown() ? wxNavigationKeyEvent::IsBackward
                                 : wxNavigationKeyEvent::IsForward);
      return;
    default:
      event.Skip();
  }
}

void DeviceRows::Paint() {
  wxAutoBufferedPaintDC buffer(this);
  buffer.SetBackground(wxBrush(Colours().popup));
  buffer.Clear();
  wxGCDC dc(buffer);
  const wxRect all(GetClientSize());
  const int corner = Px(this, 8);
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(wxBrush(Colours().surface));
  dc.DrawRoundedRectangle(all, corner);
  for (std::size_t row = 0; row < devices_.size(); ++row) {
    const auto area = RowArea(static_cast<int>(row));
    if (area.Intersects(all)) DrawRow(dc, row, area);
  }
  dc.SetPen(wxPen(Colours().border));
  dc.SetBrush(*wxTRANSPARENT_BRUSH);
  dc.DrawRoundedRectangle(all, corner);
}

void DeviceRows::DrawRow(wxDC& dc, std::size_t row, const wxRect& area) const {
  const auto& device = devices_[row];
  if (static_cast<int>(row) == selected_) {
    wxRect pill = area;
    pill.Deflate(Px(this, 4));
    dc.SetBrush(wxBrush(Colours().row));
    dc.SetPen(HasFocus() ? wxPen(Colours().accent) : *wxTRANSPARENT_PEN);
    dc.DrawRoundedRectangle(pill, Px(this, 6));
  }
  if (row > 0) {
    dc.SetPen(wxPen(Colours().border));
    dc.DrawLine(area.x, area.y, area.GetRight() + 1, area.y);
  }
  const int side = Px(this, kIconSize);
  const wxRect icon(area.x + Px(this, 16), area.y, side, area.height);
  DrawIcon(dc, this, IconOf(device.form), icon,
           device.ours ? Colours().accent : Colours().muted, kIconSize);

  const auto button = Button(area);
  const int left = icon.GetRight() + 1 + Px(this, 14);
  const int room = std::max(button.x - Px(this, 8) - left, 1);
  const wxFont bold = UiFont(10, wxFONTWEIGHT_BOLD);
  const wxFont small = UiFont(9.5);
  dc.SetFont(small);
  const int below = dc.GetCharHeight();
  dc.SetFont(bold);
  const int gap = Px(this, 2);
  const int top = area.y + (area.height - dc.GetCharHeight() - gap - below) / 2;
  dc.SetTextForeground(Colours().bright);
  dc.DrawText(wxControl::Ellipsize(Utf(device.name), dc, wxELLIPSIZE_END, room),
              left, top);
  const int second = top + dc.GetCharHeight() + gap;
  dc.SetFont(small);
  dc.SetTextForeground(Colours().muted);
  dc.DrawText(
      wxControl::Ellipsize(
          Utf(sync::DeviceLabel(device, std::chrono::system_clock::now())), dc,
          wxELLIPSIZE_END, room),
      left, second);

  dc.SetFont(UiFont(10));
  if (static_cast<int>(row) == pointed_) {
    dc.SetPen(wxPen(Colours().outline));
    dc.SetBrush(wxBrush(Colours().raised));
    dc.DrawRoundedRectangle(button, Px(this, 8));
  }
  dc.SetTextForeground(can_rename_ ? Colours().text : Colours().muted);
  dc.DrawLabel(Tr("Rename..."), button, wxALIGN_CENTRE);
}

}  // namespace mandua::gui
