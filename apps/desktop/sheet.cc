#include "desktop/sheet.h"

#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include "desktop/theme.h"

namespace mandua::gui {
namespace {

constexpr int kRadius = 10;
// Enough to keep square children off round corners.
constexpr int kEdge = 4;

}  // namespace

Sheet::Sheet(wxWindow* parent) : wxPanel(parent) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    Refresh();
    event.Skip();
  });
}

void Sheet::SetContent(wxSizer* content) {
  auto* outer = new wxBoxSizer(wxVERTICAL);
  content_ = outer->Add(content, 1, wxEXPAND | wxALL, Px(this, kEdge));
  SetSizer(outer);
}

void Sheet::Restyle() {
  // Its children take it from here.
  SetBackgroundColour(Colours().surface);
  if (content_ != nullptr) content_->SetBorder(Px(this, kEdge));
  Refresh();
}

void Sheet::Paint() {
  wxAutoBufferedPaintDC buffer(this);
  UseScaleOf(buffer, this);
  const Theme& colours = Colours();
  buffer.SetBackground(wxBrush(colours.sidebar));
  buffer.Clear();
  wxGCDC dc(buffer);
  dc.SetPen(wxPen(colours.border));
  dc.SetBrush(wxBrush(colours.surface));
  dc.DrawRoundedRectangle(GetClientRect(), Px(this, kRadius));
}

}  // namespace mandua::gui
