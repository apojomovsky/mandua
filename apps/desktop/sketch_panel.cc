#include "desktop/sketch_panel.h"

#include <wx/dcbuffer.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>

#include "desktop/language.h"
#include "desktop/names.h"

namespace mandua::gui {
namespace {

// How high a line of Inter is, for the size of its letters.
constexpr double kLineHeight = 1.21;

}  // namespace

SketchPanel::SketchPanel(wxWindow* parent, Sketch sketch,
                         wxColour Theme::* ground)
    : wxPanel(parent), sketch_(sketch), ground_(ground) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    Refresh();
    event.Skip();
  });
  Bind(wxEVT_DPI_CHANGED, [this](wxDPIChangedEvent& event) {
    Restyle();
    event.Skip();
  });
  SetSketch(sketch);
}

void SketchPanel::SetSketch(Sketch sketch) {
  sketch_ = sketch;
  NameIt(this, Tr(DescriptionOf(sketch)));
  Refresh();
}

void SketchPanel::Restyle() {
  InvalidateBestSize();
  Refresh();
}

wxSize SketchPanel::DoGetBestClientSize() const {
  return {Px(this, kSketchWidth), Px(this, kSketchHeight)};
}

const wxColour& SketchPanel::ColourOf(Ink ink) const {
  const Theme& colours = Colours();
  const wxColour& ground = colours.*ground_;
  switch (ink) {
    case Ink::kMuted:
      return colours.muted;
    case Ink::kAccent:
      return colours.accent;
    case Ink::kGood:
      return colours.good;
    case Ink::kWarning:
      return colours.warning;
    case Ink::kText:
      return colours.text;
    case Ink::kInside:
      // In the light theme dialogs are like the surface.
      return ground == colours.surface ? colours.raised : colours.surface;
    case Ink::kGround:
      break;
  }
  return ground;
}

void SketchPanel::Paint() {
  wxAutoBufferedPaintDC dc(this);
  UseScaleOf(dc, this);
  dc.SetBackground(wxBrush(Colours().*ground_));
  dc.Clear();
  const std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
  if (!gc) return;
  const wxSize area = GetClientSize();
  const double scale = std::min(area.x / static_cast<double>(kSketchWidth),
                                area.y / static_cast<double>(kSketchHeight));
  if (scale <= 0) return;
  // On a whole pixel, where lines are sharper.
  const double left = std::floor((area.x - scale * kSketchWidth) / 2);
  const double top = std::floor((area.y - scale * kSketchHeight) / 2);
  for (const auto& shape : ShapesOf(sketch_)) {
    DrawShape(*gc, shape, left, top, scale);
  }
}

void SketchPanel::DrawShape(wxGraphicsContext& gc, const SketchShape& shape,
                            double left, double top, double scale) const {
  const wxColour& ink = ColourOf(shape.ink);
  const double x = left + shape.x * scale;
  const double y = top + shape.y * scale;
  const double width = shape.width * scale;
  const double height = shape.height * scale;
  const double radius = shape.radius * scale;
  gc.SetPen(gc.CreatePen(wxGraphicsPenInfo(ink, kSketchStroke * scale)
                             .Cap(wxCAP_ROUND)
                             .Join(wxJOIN_ROUND)));
  gc.SetBrush(shape.fill ? wxBrush(ColourOf(*shape.fill))
                         : *wxTRANSPARENT_BRUSH);
  switch (shape.kind) {
    case SketchShape::Kind::kBox:
      gc.DrawRoundedRectangle(x, y, width, height, radius);
      break;
    case SketchShape::Kind::kLine:
      gc.StrokeLine(x, y, x + width, y + height);
      break;
    case SketchShape::Kind::kArc: {
      const double degree = std::numbers::pi / 180;
      auto path = gc.CreatePath();
      path.AddArc(x, y, radius, shape.start * degree,
                  (shape.start + shape.sweep) * degree, /*clockwise=*/true);
      gc.StrokePath(path);
      break;
    }
    case SketchShape::Kind::kDot:
      gc.SetPen(*wxTRANSPARENT_PEN);
      gc.SetBrush(wxBrush(ink));
      gc.DrawEllipse(x - radius, y - radius, 2 * radius, 2 * radius);
      break;
    case SketchShape::Kind::kText: {
      const wxString text = Utf(shape.text);
      wxFont font = UiFont(10, wxFONTWEIGHT_BOLD);
      double wide = 0;
      double high = 0;
      gc.SetFont(font, ink);
      gc.GetTextExtent(text, &wide, &high);
      if (high <= 0) break;
      // Measured, as points depend on the screen.
      font.SetFractionalPointSize(font.GetFractionalPointSize() * radius *
                                  kLineHeight / high);
      gc.SetFont(font, ink);
      gc.GetTextExtent(text, &wide, &high);
      gc.DrawText(text, x - wide / 2, y - high / 2);
      break;
    }
  }
}

}  // namespace mandua::gui
