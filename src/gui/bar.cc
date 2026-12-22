#include "gui/bar.h"

#include <wx/control.h>
#include <wx/dcbuffer.h>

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
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
    const int width = GetTextExtent(right_).GetWidth() + Px(this, 32);
    if (action_ && event.GetX() >= GetClientSize().GetWidth() - width) {
      action_();
    }
  });
}

void Bar::SetLeft(const wxString& text, const wxColour& colour) {
  left_ = text;
  left_colour_ = colour;
  Refresh();
}

void Bar::SetRight(const wxString& text, const wxColour& colour) {
  right_ = text;
  right_colour_ = colour;
  Refresh();
}

void Bar::OnRightClick(std::function<void()> action) {
  action_ = std::move(action);
  SetCursor(wxCursor(wxCURSOR_HAND));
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
  const int right_width = dc.GetTextExtent(right_).GetWidth();
  const int top = (size.GetHeight() - dc.GetCharHeight()) / 2;
  dc.SetTextForeground(left_colour_);
  dc.DrawText(wxControl::Ellipsize(left_, dc, wxELLIPSIZE_END,
                                   size.GetWidth() - right_width - 3 * padding),
              padding, top);
  dc.SetTextForeground(right_colour_);
  dc.DrawText(right_, size.GetWidth() - right_width - padding, top);
}

}  // namespace mandua::gui
