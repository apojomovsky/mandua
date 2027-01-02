#include "desktop/table_view.h"

#include <wx/dcmemory.h>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

#include "desktop/theme.h"

namespace mandua::gui {
namespace {

// Pixels of the largest picture, about 96 MB.
constexpr double kLargest = 24e6;
// Graphics libraries cannot go beyond.
constexpr double kTallest = 32000;
// Measured words that are kept.
constexpr std::size_t kRemembered = 50000;

wxString Text(const std::string& text) {
  return wxString::FromUTF8(text.data(), text.size());
}

}  // namespace

// Where the lines between cells go.
struct TableView::Place {
  markdown::TableLayout layout;
  // Left and right ends of all columns, and top and bottom of all rows.
  std::vector<int> across;
  std::vector<int> down;
};

TableView::TableView(const wxWindow* window, const wxFont& font)
    : window_(window), font_(font), code_(font) {
  code_.SetFaceName("JetBrains Mono");
  code_.SetFractionalPointSize(font.GetFractionalPointSize() * 0.93);
  int height = 0;
  window->GetTextExtent(" ", nullptr, &height, nullptr, nullptr, &font_);
  line_ = height + Px(window, 3);
  side_ = Px(window, 10);
  above_ = Px(window, 5);
}

wxFont TableView::FontOf(const markdown::Span& look, bool header) const {
  wxFont font = look.code ? code_ : font_;
  if (header || look.bold) font.MakeBold();
  if (look.italic) font.MakeItalic();
  return font;
}

TableView::Place TableView::Arrange(const markdown::Block& table,
                                    int width) const {
  // Each key would measure the whole table again. The words are of one size.
  static std::unordered_map<std::string, double> measured;
  static double size = 0;
  if (size != font_.GetFractionalPointSize() || measured.size() > kRemembered) {
    measured.clear();
    size = font_.GetFractionalPointSize();
  }
  const auto count = static_cast<int>(
      table.children.empty() ? 0 : table.children[0].children.size());
  Place place;
  place.layout = markdown::LayOutTable(
      table,
      {.width = std::max<double>(width - count * 2 * side_ - (count + 1),
                                 count * line_ / 2.0)},
      [&](std::string_view text, const markdown::Span& look, bool header) {
        std::string key(1, static_cast<char>('0' + (look.code ? 1 : 0) +
                                             (header || look.bold ? 2 : 0) +
                                             (look.italic ? 4 : 0)));
        key += text;
        const auto [found, fresh] = measured.try_emplace(std::move(key), 0);
        if (fresh) {
          const wxFont font = FontOf(look, header);
          int wide = 0;
          window_->GetTextExtent(wxString::FromUTF8(text.data(), text.size()),
                                 &wide, nullptr, nullptr, nullptr, &font);
          found->second = wide;
        }
        return found->second;
      });
  int x = 0;
  place.across.push_back(x);
  for (const double column : place.layout.columns) {
    x += static_cast<int>(std::ceil(column)) + 2 * side_ + 1;
    place.across.push_back(x);
  }
  int y = 0;
  place.down.push_back(y);
  for (const auto& row : place.layout.rows) {
    y += static_cast<int>(row.lines) * line_ + 2 * above_ + 1;
    place.down.push_back(y);
  }
  return place;
}

wxBitmap TableView::Draw(const markdown::Block& table, int width) const {
  const Place place = Arrange(table, width);
  if (place.layout.columns.empty()) return {};
  const wxSize size(place.across.back() + 1, place.down.back() + 1);
  const double density = window_->GetContentScaleFactor();
  if (size.y * density > kTallest ||
      static_cast<double>(size.x) * size.y * density * density > kLargest) {
    return {};
  }
  wxBitmap bitmap;
  if (!bitmap.CreateScaled(size.x, size.y, wxBITMAP_SCREEN_DEPTH, density)) {
    return {};
  }
  const Theme& colours = Colours();
  wxMemoryDC dc(bitmap);
  UseScaleOf(dc, window_);
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(wxBrush(colours.surface));
  dc.DrawRectangle(size);
  for (std::size_t r = 0; r < place.layout.rows.size(); ++r) {
    const auto& row = place.layout.rows[r];
    if (row.header) {
      dc.SetBrush(wxBrush(colours.raised));
      dc.DrawRectangle(0, place.down[r], size.x,
                       place.down[r + 1] - place.down[r]);
    }
    for (const auto& part : row.parts) {
      const auto& look = *part.look;
      wxFont font = FontOf(look, row.header);
      if (look.strike) font.MakeStrikethrough();
      dc.SetFont(font);
      dc.SetTextForeground(look.missing              ? colours.muted
                           : !look.link.empty()      ? colours.link
                           : look.code               ? colours.code
                           : look.strike             ? colours.muted
                           : row.header || look.bold ? colours.bright
                                                     : colours.text);
      const int x = place.across[part.column] + 1 + side_ +
                    static_cast<int>(std::lround(part.x));
      const int y =
          place.down[r] + 1 + above_ + static_cast<int>(part.line) * line_;
      dc.DrawText(Text(part.text), x, y + (line_ - dc.GetCharHeight()) / 2);
    }
  }
  dc.SetBrush(wxBrush(colours.border));
  for (const int x : place.across) dc.DrawRectangle(x, 0, 1, size.y);
  for (const int y : place.down) dc.DrawRectangle(0, y, size.x, 1);
  dc.SelectObject(wxNullBitmap);
  return bitmap;
}

std::optional<TableSpot> TableView::At(const markdown::Block& table, int width,
                                       const wxPoint& point) const {
  const Place place = Arrange(table, width);
  if (place.layout.columns.empty()) return std::nullopt;
  const auto find = [](const std::vector<int>& ends, int at) {
    const auto after = std::upper_bound(ends.begin() + 1, ends.end() - 1, at);
    return static_cast<std::size_t>(after - ends.begin() - 1);
  };
  const std::size_t r = find(place.down, point.y);
  const std::size_t c = find(place.across, point.x);
  const auto& cells = table.children[r].children;
  if (cells.empty()) return std::nullopt;
  TableSpot spot;
  spot.begin = cells[std::min(c, cells.size() - 1)].begin.value_or(0);
  const auto& row = place.layout.rows[r];
  for (const auto& part : row.parts) {
    if (part.column != c || part.look->link.empty()) continue;
    int wide = 0;
    const wxFont font = FontOf(*part.look, row.header);
    window_->GetTextExtent(Text(part.text), &wide, nullptr, nullptr, nullptr,
                           &font);
    const wxRect area(
        place.across[c] + 1 + side_ + static_cast<int>(std::lround(part.x)),
        place.down[r] + 1 + above_ + static_cast<int>(part.line) * line_, wide,
        line_);
    if (area.Contains(point)) {
      spot.link = markdown::Link{part.look->link, part.look->wiki};
    }
  }
  return spot;
}

}  // namespace mandua::gui
