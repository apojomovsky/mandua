#include "desktop/masthead.h"

#include <algorithm>

#include "desktop/language.h"
#include "desktop/logo.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

constexpr int kSmall = 78;
constexpr int kLarge = 210;
constexpr int kMostAbove = 120;

wxString Name() {
  return "Mandu'a";
}

}  // namespace

void Masthead::Choose(int room, int below) {
  const int spare = room - below - Px(window_, kLarge);
  large_ = spare >= 0;
  above_ = std::clamp(spare / 3, 0, Px(window_, kMostAbove));
}

int Masthead::Height() const {
  return large_ ? above_ + Px(window_, kLarge) : Px(window_, kSmall);
}

void Masthead::DrawLogo(wxDC& dc, const wxPoint& at, int side) {
  if (!logo_.IsOk() || logo_.GetWidth() != side) {
    logo_ = Logo(side).GetBitmap(wxSize(side, side));
  }
  dc.DrawBitmap(logo_, at, /*useMask=*/true);
}

void Masthead::Draw(wxDC& dc, const wxRect& column) {
  const Theme& colours = Colours();
  const wxString about = Tr("your second brain");
  if (large_) {
    const int middle = column.x + column.width / 2;
    const int side = Px(window_, 96);
    int top = above_ + Px(window_, 20);
    DrawLogo(dc, {middle - side / 2, top}, side);
    top += side + Px(window_, 2);
    dc.SetFont(UiFont(24, wxFONTWEIGHT_BOLD));
    dc.SetTextForeground(colours.bright);
    const wxSize name = dc.GetTextExtent(Name());
    dc.DrawText(Name(), middle - name.x / 2, top);
    top += name.y + Px(window_, 4);
    dc.SetFont(UiFont(12));
    dc.SetTextForeground(colours.muted);
    dc.DrawText(about, middle - dc.GetTextExtent(about).x / 2, top);
    return;
  }
  const int side = Px(window_, 44);
  const int middle = Px(window_, 40);
  // Its square has more room under the drawing than over it.
  DrawLogo(dc, {column.x, middle - side / 2 + Px(window_, 5)}, side);
  int left = column.x + side + Px(window_, 14);
  dc.SetFont(UiFont(18, wxFONTWEIGHT_BOLD));
  dc.SetTextForeground(colours.bright);
  const wxSize name = dc.GetTextExtent(Name());
  const int top = middle - name.y / 2;
  dc.DrawText(Name(), left, top);
  left += name.x + Px(window_, 14);
  dc.SetFont(UiFont(11));
  dc.SetTextForeground(colours.muted);
  const wxSize more = dc.GetTextExtent(about);
  if (left + more.x > column.GetRight()) return;
  dc.DrawText(about, left, top + (name.y - more.y) * 7 / 10);
}

}  // namespace mandua::gui
