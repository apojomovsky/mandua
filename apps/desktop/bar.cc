#include "desktop/bar.h"

#include <wx/control.h>
#include <wx/dcbuffer.h>
#include <wx/dcclient.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <utility>

namespace mandua::gui {

Bar::Bar(wxWindow* parent, const Style& style)
    : wxPanel(parent), style_(style) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Restyle();
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    Refresh();
    event.Skip();
  });
  Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
    Point(event.GetX());
  });
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
    if (OnItem(event.GetX())) item_action_();
  });
}

void Bar::SetLeft(const wxString& text, const wxColour& colour, bool whole) {
  left_ = text;
  whole_ = whole;
  left_colour_ = colour;
  Refresh();
}

void Bar::SetRight(const wxString& text, const wxColour& colour,
                   const wxString& shorter) {
  right_ = text;
  shorter_ = shorter;
  right_colour_ = colour;
  Refresh();
}

void Bar::SetItem(std::optional<Item> item) {
  item_ = std::move(item);
  // The tooltip may be showing.
  if (pointed_) {
    if (item_) {
      if (GetToolTipText() != item_->hint) SetToolTip(item_->hint);
    } else {
      Point(-1);
    }
  }
  Refresh();
}

void Bar::OnItemClick(std::function<void()> action) {
  item_action_ = std::move(action);
}

int Bar::ItemWidth(const wxString& text) const {
  if (!item_) return 0;
  const int dot = Px(this, 7);
  if (text.empty()) return dot;
  return dot + Px(this, 6) + GetTextExtent(text).GetWidth();
}

// The most that leaves room for the left text, or the least there is.
Bar::Room Bar::Arrange() const {
  const wxString text = item_ ? item_->text : wxString();
  const int padding = Px(this, 16);
  if (style_.leading) {
    // It is cut short rather than left out.
    const int space = GetClientSize().GetWidth() - padding - ItemWidth(" ");
    const wxString all = item_ ? item_->more + text : text;
    if (GetTextExtent(all).GetWidth() <= space) return {all, "", 0};
    wxClientDC dc(const_cast<Bar*>(this));
    dc.SetFont(GetFont());
    return {wxControl::Ellipsize(text, dc, wxELLIPSIZE_END, std::max(0, space)),
            "", 0};
  }
  const wxString& least = shorter_.empty() ? right_ : shorter_;
  Room choices[] = {{item_ ? item_->more + text : text, right_},
                    {text, right_},
                    {text, least},
                    {"", least}};
  const int wanted = GetTextExtent(left_).GetWidth();
  const int needed = whole_ ? wanted : std::min(wanted, Px(this, 120));
  for (Room& room : choices) {
    room.left = GetClientSize().GetWidth() - (item_ ? 3 : 2) * padding -
                GetTextExtent(room.right).GetWidth() - ItemWidth(room.item);
    if (room.left >= needed) return room;
  }
  // The state matters more than the name of the note, which is in its tab.
  return whole_ ? choices[3] : choices[2];
}

int Bar::ItemLeft(const Room& room) const {
  const int padding = Px(this, 16);
  if (style_.leading) return padding;
  return GetClientSize().GetWidth() - 2 * padding -
         GetTextExtent(room.right).GetWidth() - ItemWidth(room.item);
}

bool Bar::OnItem(int x) const {
  if (x < 0 || !item_ || !item_action_) return false;
  const int margin = Px(this, 8);
  const Room room = Arrange();
  const int left = ItemLeft(room);
  return x >= left - margin && x < left + ItemWidth(room.item) + margin;
}

void Bar::Point(int x) {
  const bool on = OnItem(x);
  if (on == pointed_) return;
  pointed_ = on;
  if (on) {
    SetToolTip(item_->hint);
    SetCursor(wxCursor(wxCURSOR_HAND));
  } else {
    UnsetToolTip();
    SetCursor(wxNullCursor);
  }
}

void Bar::Restyle() {
  SetFont(UiFont(style_.points, style_.weight));
  SetMinSize(wxSize(-1, Px(this, style_.height)));
  Refresh();
}

void Bar::Paint() {
  wxAutoBufferedPaintDC dc(this);
  dc.SetBackground(wxBrush(Colours().*style_.background));
  dc.Clear();
  dc.SetFont(GetFont());
  const wxSize size = GetClientSize();
  const int padding = Px(this, 16);
  const Room room = Arrange();
  const int right_width = dc.GetTextExtent(room.right).GetWidth();
  const int top = (size.GetHeight() - dc.GetCharHeight()) / 2;
  dc.SetTextForeground(left_colour_);
  if (room.left >= Px(this, 60) ||
      room.left >= dc.GetTextExtent(left_).GetWidth()) {
    dc.DrawText(wxControl::Ellipsize(left_, dc, wxELLIPSIZE_END, room.left),
                padding, top);
  }
  dc.SetTextForeground(right_colour_);
  dc.DrawText(room.right, size.GetWidth() - right_width - padding, top);
  if (!item_) return;
  const int left = ItemLeft(room);
  if (!room.item.empty()) {
    dc.SetTextForeground(Colours().muted);
    dc.DrawText(room.item, left + Px(this, 13), top);
  }
  wxGCDC smooth(dc);
  const int dot = Px(this, 7);
  smooth.SetPen(*wxTRANSPARENT_PEN);
  smooth.SetBrush(wxBrush(item_->colour));
  smooth.DrawEllipse(left, (size.GetHeight() - dot) / 2, dot, dot);
}

}  // namespace mandua::gui
