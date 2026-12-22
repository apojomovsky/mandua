#include "gui/bar.h"

#include <wx/control.h>
#include <wx/dcbuffer.h>

#include <utility>

namespace mandua::gui {

Bar::Bar(wxWindow* parent, const Style& style)
    : wxPanel(parent), background_(style.background) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  SetFont(style.font);
  SetMinSize(wxSize(-1, FromDIP(style.height)));
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    Refresh();
    event.Skip();
  });
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
    const int width = GetTextExtent(right_).GetWidth() + FromDIP(32);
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

void Bar::Paint() {
  wxAutoBufferedPaintDC dc(this);
  dc.SetBackground(wxBrush(background_));
  dc.Clear();
  dc.SetFont(GetFont());
  const wxSize size = GetClientSize();
  const int padding = FromDIP(16);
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
