#include "desktop/bar.h"

#include <wx/control.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace mandua::gui {
namespace {

// Side of the picture, which is the logo.
constexpr int kPicture = 28;

}  // namespace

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
    const Part part = PartAt(event.GetX());
    if (part == Part::kItem) item_action_();
    if (part == Part::kRight) action_();
  });
}

void Bar::SetPicture(const wxBitmapBundle& picture) {
  picture_ = picture;
  Refresh();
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

void Bar::OnRightClick(std::function<void()> action, const wxString& hint) {
  action_ = std::move(action);
  hint_ = hint;
}

void Bar::SetItem(std::optional<Item> item) {
  item_ = std::move(item);
  // The tooltip may be showing.
  if (pointed_ == Part::kItem) {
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
  const int icon = Px(this, item_->icon == Item::Icon::kDot ? 7 : 16);
  if (text.empty()) return icon;
  return icon + Px(this, 6) + GetTextExtent(text).GetWidth();
}

int Bar::Start() const {
  return Px(this, picture_.IsOk() ? 16 + kPicture + 8 : 16);
}

// The most that leaves room for the left text, or the least there is.
Bar::Room Bar::Arrange() const {
  const wxString text = item_ ? item_->text : wxString();
  const wxString& least = shorter_.empty() ? right_ : shorter_;
  Room choices[] = {{item_ ? item_->more + text : text, right_},
                    {text, right_},
                    {text, least},
                    {"", least}};
  const int padding = Px(this, 16);
  const int wanted = GetTextExtent(left_).GetWidth();
  const int needed = whole_ ? wanted : std::min(wanted, Px(this, 120));
  for (Room& room : choices) {
    room.left = GetClientSize().GetWidth() - Start() -
                (item_ ? 3 : 2) * padding -
                GetTextExtent(room.right).GetWidth() - ItemWidth(room.item);
    if (room.left >= needed) return room;
  }
  // The state matters more than the name of the note, which is in its tab.
  return whole_ ? choices[3] : choices[2];
}

Bar::Part Bar::PartAt(int x) const {
  const int margin = Px(this, 16);
  const Room room = Arrange();
  const int right = GetClientSize().GetWidth() - margin -
                    GetTextExtent(room.right).GetWidth() - margin / 2;
  if (x < 0) return Part::kNone;
  if (action_ && x >= right) return Part::kRight;
  if (item_ && item_action_ && x < right &&
      x >= right - ItemWidth(room.item) - margin) {
    return Part::kItem;
  }
  return Part::kNone;
}

void Bar::Point(int x) {
  const Part part = PartAt(x);
  if (part == pointed_) return;
  pointed_ = part;
  if (part == Part::kNone) {
    UnsetToolTip();
    SetCursor(wxNullCursor);
  } else {
    SetToolTip(part == Part::kItem ? item_->hint : hint_);
    SetCursor(wxCursor(wxCURSOR_HAND));
  }
}

void Bar::Restyle() {
  SetFont(UiFont(style_.points, style_.weight));
  SetMinSize(wxSize(-1, Px(this, style_.height)));
  Refresh();
}

// A folder with a tab and a plus sign, 16 units wide.
void Bar::DrawNewFolder(wxDC& dc, int left, int middle,
                        const wxColour& colour) const {
  const auto at = [&](double x, double y) {
    return wxPoint(left + Px(this, 1) * static_cast<int>(x) +
                       (Px(this, 16) - 16 * Px(this, 1)) / 2,
                   middle + Px(this, 1) * static_cast<int>(y));
  };
  dc.SetPen(wxPen(colour, std::max(1, Px(this, 1))));
  dc.SetBrush(*wxTRANSPARENT_BRUSH);
  const wxPoint outline[] = {at(1, -6),  at(6, -6), at(8, -4),
                             at(15, -4), at(15, 6), at(1, 6)};
  dc.DrawPolygon(6, outline);
  dc.DrawLine(at(8, -2), at(8, 5));
  dc.DrawLine(at(5, 1), at(12, 1));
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
  if (picture_.IsOk()) {
    const int side = Px(this, kPicture);
    // As many pixels as the screen has there, so that it stays sharp.
    const double scale = GetContentScaleFactor();
    const int pixels = static_cast<int>(std::lround(side * scale));
    wxBitmap picture = picture_.GetBitmap(wxSize(pixels, pixels));
    picture.SetScaleFactor(scale);
    // The logo is three quarters as tall as its square, and at the top of it.
    dc.DrawBitmap(picture, padding, (size.GetHeight() - side * 3 / 4) / 2,
                  /*useMask=*/true);
  }
  dc.SetTextForeground(left_colour_);
  if (room.left >= Px(this, 60) ||
      room.left >= dc.GetTextExtent(left_).GetWidth()) {
    dc.DrawText(wxControl::Ellipsize(left_, dc, wxELLIPSIZE_END, room.left),
                Start(), top);
  }
  dc.SetTextForeground(right_colour_);
  dc.DrawText(room.right, size.GetWidth() - right_width - padding, top);
  if (!item_) return;
  const int left =
      size.GetWidth() - right_width - 2 * padding - ItemWidth(room.item);
  if (!room.item.empty()) {
    dc.SetTextForeground(Colours().muted);
    dc.DrawText(room.item, left + Px(this, 13), top);
  }
  wxGCDC smooth(dc);
  if (item_->icon == Item::Icon::kDot) {
    const int dot = Px(this, 7);
    smooth.SetPen(*wxTRANSPARENT_PEN);
    smooth.SetBrush(wxBrush(item_->colour));
    smooth.DrawEllipse(left, (size.GetHeight() - dot) / 2, dot, dot);
  } else {
    DrawNewFolder(smooth, left, size.GetHeight() / 2, item_->colour);
  }
}

}  // namespace mandua::gui
