#include "desktop/bar.h"

#include <wx/control.h>
#include <wx/dcbuffer.h>
#include <wx/dcclient.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <utility>

#include "desktop/names.h"
#include "desktop/theme.h"

namespace mandua::gui {

Bar::Bar(wxWindow* parent, const Style& style)
    : wxPanel(parent), style_(style) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Restyle();
  SetCanFocus(false);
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
    if (OnItem(event.GetX())) return item_action_();
    if (!OnLink(event.GetX())) return;
    // It may offer something else.
    const auto action = link_action_;
    action();
  });
  Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& event) {
    const int key = event.GetKeyCode();
    const bool press =
        key == WXK_RETURN || key == WXK_NUMPAD_ENTER || key == WXK_SPACE;
    if (!press || event.HasAnyModifiers() || !item_ || !item_action_) {
      return event.Skip();
    }
    item_action_();
  });
  for (const auto& type : {wxEVT_SET_FOCUS, wxEVT_KILL_FOCUS}) {
    Bind(type, [this](wxFocusEvent& event) {
      Refresh();
      event.Skip();
    });
  }
}

void Bar::SetLeft(const wxString& text, const wxColour& colour, bool whole) {
  left_ = text;
  whole_ = whole;
  left_colour_ = colour;
  Refresh();
}

void Bar::SetLink(const wxString& word) {
  if (link_ == word) return;
  link_ = word;
  Point(-1);
  Refresh();
}

void Bar::OnLinkClick(std::function<void()> action) {
  link_action_ = std::move(action);
}

int Bar::LinkWidth() const {
  return link_.empty() ? 0 : Px(this, 14) + GetTextExtent(link_).GetWidth();
}

int Bar::LinkLeft(const Room& room) const {
  return Px(this, 16 + 14) +
         std::min(GetTextExtent(left_).GetWidth(), room.left - LinkWidth());
}

bool Bar::OnLink(int x) const {
  if (x < 0 || link_.empty() || !link_action_) return false;
  const int left = LinkLeft(Arrange());
  const int margin = Px(this, 6);
  return x >= left - margin &&
         x < left + GetTextExtent(link_).GetWidth() + margin;
}

void Bar::SetRight(const wxString& text, const wxColour& colour,
                   const wxString& shorter) {
  right_ = text;
  shorter_ = shorter;
  right_colour_ = colour;
  Refresh();
}

void Bar::SetState(const wxString& word, const wxColour& colour,
                   const std::vector<wxString>& words) {
  if (state_ == word && state_colour_ == colour && states_ == words) return;
  state_ = word;
  state_colour_ = colour;
  states_ = words;
  Refresh();
}

int Bar::StateWidth() const {
  if (state_.empty()) return 0;
  int width = GetTextExtent(state_).GetWidth();
  for (const auto& word : states_) {
    width = std::max(width, GetTextExtent(word).GetWidth());
  }
  return width + Px(this, 16);
}

// Of the right text and the state before it.
int Bar::RightWidth(const Room& room) const {
  return GetTextExtent(room.right).GetWidth() + (room.state ? StateWidth() : 0);
}

void Bar::SetItem(std::optional<Item> item) {
  item_ = std::move(item);
  if (item_) NameIt(this, item_->text.empty() ? item_->hint : item_->text);
  // GTK moves the focus by itself, and has to be told.
  SetCanFocus(AcceptsFocusFromKeyboard());
  // The tooltip may be showing.
  if (pointed_ && link_.empty()) {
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
  SetCanFocus(AcceptsFocusFromKeyboard());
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
  const bool state = !state_.empty();
  Room choices[] = {{item_ ? item_->more + text : text, right_, state},
                    {text, right_, state},
                    {text, least, state},
                    {text, least},
                    {"", least},
                    {"", ""}};
  const int wanted = GetTextExtent(left_).GetWidth() + LinkWidth();
  const int needed = whole_ ? wanted : std::min(wanted, Px(this, 120));
  for (Room& room : choices) {
    // Only what has to be read whole takes all of it.
    if (&room == &choices[5] && !whole_) break;
    room.left = GetClientSize().GetWidth() - (item_ ? 3 : 2) * padding -
                RightWidth(room) - ItemWidth(room.item);
    if (room.left >= needed) return room;
  }
  // The state matters more than the name of the note, which is in its tab.
  return whole_ ? choices[5] : choices[3];
}

int Bar::ItemLeft(const Room& room) const {
  const int padding = Px(this, 16);
  if (style_.leading) return padding;
  return GetClientSize().GetWidth() - 2 * padding - RightWidth(room) -
         ItemWidth(room.item);
}

bool Bar::OnItem(int x) const {
  if (x < 0 || !item_ || !item_action_) return false;
  const int margin = Px(this, 8);
  const Room room = Arrange();
  const int left = ItemLeft(room);
  return x >= left - margin && x < left + ItemWidth(room.item) + margin;
}

void Bar::Point(int x) {
  const bool link = OnLink(x);
  const bool on = link || OnItem(x);
  if (on == pointed_) return;
  pointed_ = on;
  if (on) {
    if (!link) SetToolTip(item_->hint);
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
  UseScaleOf(dc, this);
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
    dc.DrawText(wxControl::Ellipsize(left_, dc, wxELLIPSIZE_END,
                                     std::max(0, room.left - LinkWidth())),
                padding, top);
    if (!link_.empty()) {
      dc.SetTextForeground(Colours().link);
      dc.DrawText(link_, LinkLeft(room), top);
    }
  }
  dc.SetTextForeground(right_colour_);
  dc.DrawText(room.right, size.GetWidth() - right_width - padding, top);
  if (room.state) {
    dc.SetTextForeground(state_colour_);
    dc.DrawText(state_,
                size.GetWidth() - padding - right_width - Px(this, 16) -
                    dc.GetTextExtent(state_).GetWidth(),
                top);
  }
  if (!item_) return;
  const int left = ItemLeft(room);
  if (!room.item.empty()) {
    dc.SetTextForeground(Colours().muted);
    dc.DrawText(room.item, left + Px(this, 13), top);
  }
  wxGCDC smooth(dc);
  if (HasFocus()) {
    wxRect around(left, 0, ItemWidth(room.item), size.GetHeight());
    around.Inflate(Px(this, 7), -Px(this, 5));
    smooth.SetPen(wxPen(Colours().accent));
    smooth.SetBrush(*wxTRANSPARENT_BRUSH);
    smooth.DrawRoundedRectangle(around, Px(this, 6));
  }
  const int dot = Px(this, 7);
  smooth.SetPen(*wxTRANSPARENT_PEN);
  smooth.SetBrush(wxBrush(item_->colour));
  smooth.DrawEllipse(left, (size.GetHeight() - dot) / 2, dot, dot);
}

}  // namespace mandua::gui
