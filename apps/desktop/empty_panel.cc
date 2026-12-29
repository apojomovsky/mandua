#include "desktop/empty_panel.h"

#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <cstddef>
#include <utility>

#include "desktop/language.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

constexpr int kWidth = 300;
constexpr int kRow = 34;
constexpr int kTitle = 44;
constexpr int kTitlePlace = -1;

}  // namespace

EmptyPanel::EmptyPanel(wxWindow* parent, std::vector<Offer> offers)
    : wxPanel(parent), offers_(std::move(offers)) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    Refresh();
    event.Skip();
  });
  Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
    const int offer = OfferAt(event.GetPosition());
    if (std::exchange(hover_, offer) == offer) return;
    SetCursor(offer < 0 ? wxNullCursor : wxCursor(wxCURSOR_HAND));
    Refresh();
  });
  Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) {
    hover_ = -1;
    Refresh();
  });
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
    const int offer = OfferAt(event.GetPosition());
    if (offer < 0) return;
    // It may hide this panel, not while the click is being handled.
    CallAfter(Possible()[static_cast<std::size_t>(offer)]->run);
  });
}

std::vector<const EmptyPanel::Offer*> EmptyPanel::Possible() const {
  std::vector<const Offer*> possible;
  for (const auto& offer : offers_) {
    if (!offer.possible || offer.possible()) possible.push_back(&offer);
  }
  return possible;
}

wxRect EmptyPanel::Place(int offer) const {
  const wxSize size = GetClientSize();
  const int row = Px(this, kRow);
  const int title = Px(this, kTitle);
  const int width = std::min(Px(this, kWidth), size.x - Px(this, 48));
  // With room for all, so that nothing moves if there is one less.
  const int height = title + row * static_cast<int>(offers_.size());
  const wxRect all((size.x - width) / 2, (size.y - height) / 2, width, height);
  if (offer == kTitlePlace) return {all.x, all.y, width, title};
  return {all.x, all.y + title + offer * row, width, row};
}

int EmptyPanel::OfferAt(const wxPoint& point) const {
  const int count = static_cast<int>(Possible().size());
  for (int offer = 0; offer < count; ++offer) {
    if (Place(offer).Inflate(Px(this, 8), 0).Contains(point)) return offer;
  }
  return -1;
}

void EmptyPanel::Paint() {
  wxAutoBufferedPaintDC buffer(this);
  UseScaleOf(buffer, this);
  const Theme& colours = Colours();
  buffer.SetBackground(wxBrush(colours.surface));
  buffer.Clear();
  wxGCDC dc(buffer);
  const auto write = [&](const wxString& text, const wxRect& area, int align,
                         const wxColour& colour) {
    dc.SetTextForeground(colour);
    dc.DrawLabel(text, area, align | wxALIGN_CENTRE_VERTICAL);
  };
  dc.SetFont(UiFont(14, wxFONTWEIGHT_BOLD));
  write(Tr("No note is open"), Place(kTitlePlace), wxALIGN_LEFT,
        colours.bright);
  dc.SetFont(UiFont(11));
  int row = 0;
  for (const auto* offer : Possible()) {
    const wxRect area = Place(row);
    if (row == hover_) {
      dc.SetBrush(wxBrush(colours.raised));
      dc.SetPen(*wxTRANSPARENT_PEN);
      dc.DrawRoundedRectangle(wxRect(area).Inflate(Px(this, 8), -1),
                              Px(this, 6));
    }
    write(offer->label, area, wxALIGN_LEFT, colours.text);
    write(offer->keys, area, wxALIGN_RIGHT, colours.muted);
    ++row;
  }
}

}  // namespace mandua::gui
