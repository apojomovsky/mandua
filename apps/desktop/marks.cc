#include "desktop/marks.h"

#include <wx/brush.h>
#include <wx/pen.h>

#include <algorithm>
#include <cmath>

#include "desktop/theme.h"

namespace mandua::gui {

void DrawBullet(wxGraphicsContext& gc, const wxWindow* window,
                const wxRect& box) {
  const double radius = Px(window, 5) / 2.0;
  gc.SetPen(*wxTRANSPARENT_PEN);
  gc.SetBrush(wxBrush(Colours().accent));
  gc.DrawEllipse(box.x + box.width / 2.0 - radius,
                 box.y + box.height / 2.0 - radius, 2 * radius, 2 * radius);
}

void DrawTask(wxGraphicsContext& gc, const wxWindow* window, const wxRect& box,
              bool done) {
  const Theme& colours = Colours();
  const double side = Px(window, 14);
  const double x = box.x + 0.5;
  const double y = std::floor(box.y + box.height / 2.0 - side / 2) + 0.5;
  gc.SetPen(wxPen(done ? colours.accent : colours.muted, Px(window, 1)));
  gc.SetBrush(done ? wxBrush(colours.accent) : *wxTRANSPARENT_BRUSH);
  gc.DrawRoundedRectangle(x, y, side, side, Px(window, 3));
  if (!done) return;
  gc.SetPen(wxPen(colours.surface, Px(window, 2)));
  const wxPoint2DDouble tick[] = {{x + side * 0.24, y + side * 0.52},
                                  {x + side * 0.43, y + side * 0.72},
                                  {x + side * 0.78, y + side * 0.30}};
  gc.StrokeLines(3, tick);
}

void DrawRule(wxGraphicsContext& gc, const wxWindow* window,
              const wxRect& box) {
  gc.SetPen(*wxTRANSPARENT_PEN);
  gc.SetBrush(wxBrush(Colours().border));
  gc.DrawRectangle(box.x, box.y + box.height / 2.0, box.width, Px(window, 1));
}

wxRect StrikeLine(const wxFont& font, int from, int to, int baseline) {
  // Half as high as small letters, which is about this in most fonts. The size
  // is that of a row, with the room above and below the letters.
  constexpr double middle = 0.225;
  const int size = font.GetPixelSize().GetHeight();
  const int height = std::max(1, static_cast<int>(std::lround(size / 20.0)));
  const auto top =
      static_cast<int>(std::lround(baseline - size * middle - height / 2.0));
  return {from, top, to - from, height};
}

}  // namespace mandua::gui
