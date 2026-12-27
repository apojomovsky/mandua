#include "desktop/format_bar.h"

#include <wx/dcbuffer.h>
#include <wx/menu.h>

#include <algorithm>
#include <memory>
#include <utility>

#include "desktop/language.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

using markdown::Format;

constexpr std::pair<Format, const char*> kStyles[] = {
    {Format::kText, Mark("Text")},
    {Format::kTitle, Mark("Title")},
    {Format::kSubtitle, Mark("Subtitle")},
    {Format::kSection, Mark("Section")},
};

wxString NameOf(Format style) {
  for (const auto& [format, name] : kStyles) {
    if (format == style) return Tr(name);
  }
  return "";
}

}  // namespace

const std::vector<FormatBar::Button>& FormatBar::Buttons() {
  static const std::vector<Button> buttons = {
      {Format::kText, Mark("Text style")},
      {Format::kText, nullptr},
      {Format::kBold, Mark("Bold")},
      {Format::kItalic, Mark("Italic")},
      {Format::kText, nullptr},
      {Format::kBullets, Mark("Bulleted list")},
      {Format::kNumbers, Mark("Numbered list")},
      {Format::kTasks, Mark("Checklist")},
      {Format::kTasks, Mark("Set date"), /*date=*/true},
      {Format::kText, nullptr},
      {Format::kQuote, Mark("Quote")},
      {Format::kCode, Mark("Code")},
      {Format::kLink, Mark("Link")},
  };
  return buttons;
}

FormatBar::FormatBar(wxWindow* parent, std::function<void(Format)> apply,
                     std::function<void()> set_date)
    : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
               wxBORDER_NONE),
      apply_(std::move(apply)),
      set_date_(std::move(set_date)) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Restyle();
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
    const int index = At(event.GetPosition());
    if (index == hovered_) return;
    hovered_ = index;
    if (index >= 0) {
      SetToolTip(Tr(Buttons()[static_cast<std::size_t>(index)].tip));
    } else {
      UnsetToolTip();
    }
    SetCursor(index >= 0 ? wxCursor(wxCURSOR_HAND) : wxNullCursor);
    Refresh();
  });
  Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) {
    hovered_ = -1;
    Refresh();
  });
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
    const int index = At(event.GetPosition());
    if (index == 0) {
      ChooseStyle();
    } else if (index > 0) {
      const auto& button = Buttons()[static_cast<std::size_t>(index)];
      button.date ? set_date_() : apply_(button.format);
    }
  });
}

void FormatBar::SetActive(bool active) {
  if (active == active_) return;
  active_ = active;
  Refresh();
}

void FormatBar::SetTextStyle(Format style) {
  if (style == style_) return;
  style_ = style;
  Refresh();
}

void FormatBar::SetIndent(int margin) {
  if (margin == indent_) return;
  indent_ = margin;
  Refresh();
}

void FormatBar::Restyle() {
  SetFont(UiFont(9.5));
  SetMinSize(wxSize(-1, Px(this, 34)));
  Refresh();
}

int FormatBar::Start() const {
  // Lines up with the text, unless the pane is too narrow for that.
  const auto& buttons = Buttons();
  int width = 0;
  for (std::size_t i = 0; i < buttons.size(); ++i) {
    width += i == 0                      ? Px(this, 84)
             : buttons[i].tip == nullptr ? Px(this, 13)
                                         : Px(this, 28);
  }
  return std::clamp(GetClientSize().GetWidth() - width, Px(this, 4),
                    std::max(Px(this, 4), indent_ - Px(this, 8)));
}

wxRect FormatBar::Area(std::size_t index) const {
  const auto& buttons = Buttons();
  int x = Start();
  int width = 0;
  for (std::size_t i = 0; i <= index; ++i) {
    x += width;
    width = i == 0                      ? Px(this, 84)
            : buttons[i].tip == nullptr ? Px(this, 13)
                                        : Px(this, 28);
  }
  const int height = Px(this, 26);
  return {x, (GetClientSize().GetHeight() - height) / 2, width, height};
}

int FormatBar::At(const wxPoint& point) const {
  if (!active_) return -1;
  for (std::size_t i = 0; i < Buttons().size(); ++i) {
    if (Buttons()[i].tip != nullptr && Area(i).Contains(point)) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

void FormatBar::ChooseStyle() {
  wxMenu menu;
  for (const auto& [format, name] : kStyles) {
    auto* item = menu.AppendCheckItem(wxID_ANY, Tr(name));
    item->Check(format == style_);
    menu.Bind(
        wxEVT_MENU,
        [this, format = format](wxCommandEvent&) {
          // Choosing the current style again keeps it.
          if (format != style_) apply_(format);
        },
        item->GetId());
  }
  PopupMenu(&menu, wxPoint(Area(0).x, Area(0).GetBottom()));
}

void FormatBar::Paint() {
  wxAutoBufferedPaintDC dc(this);
  const Theme& colours = Colours();
  dc.SetBackground(wxBrush(colours.surface));
  dc.Clear();
  if (!active_) return;
  const std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
  for (std::size_t i = 0; i < Buttons().size(); ++i) {
    const wxRect area = Area(i);
    if (Buttons()[i].tip == nullptr) {
      gc->SetPen(*wxTRANSPARENT_PEN);
      gc->SetBrush(wxBrush(colours.border));
      gc->DrawRectangle(area.x + area.width / 2, area.y + Px(this, 5), 1,
                        area.height - 2 * Px(this, 5));
      continue;
    }
    const bool hovered = static_cast<int>(i) == hovered_;
    if (hovered) {
      gc->SetPen(*wxTRANSPARENT_PEN);
      gc->SetBrush(wxBrush(colours.raised));
      gc->DrawRoundedRectangle(area.x, area.y, area.width, area.height,
                               Px(this, 5));
    }
    const wxColour& colour = hovered ? colours.bright : colours.muted;
    if (i > 0) {
      DrawIcon(*gc, Buttons()[i], area, colour);
      continue;
    }
    gc->SetFont(GetFont(), colour);
    double width = 0;
    double height = 0;
    gc->GetTextExtent(NameOf(style_), &width, &height);
    const double middle = area.y + area.height / 2.0;
    gc->DrawText(NameOf(style_), area.x + Px(this, 8), middle - height / 2);
    const double x = area.GetRight() - Px(this, 14);
    const double step = Px(this, 3);
    gc->SetPen(wxPen(colour, Px(this, 1)));
    const wxPoint2DDouble chevron[] = {{x, middle - step / 2},
                                       {x + step, middle + step / 2},
                                       {x + 2 * step, middle - step / 2}};
    gc->StrokeLines(3, chevron);
  }
}

void FormatBar::DrawIcon(wxGraphicsContext& gc, const Button& button,
                         const wxRect& area, const wxColour& colour) {
  // Icons are drawn on a grid of 16 units.
  const double unit = Px(this, 160) / 160.0;
  const double left = area.x + (area.width - 16 * unit) / 2;
  const double top = area.y + (area.height - 16 * unit) / 2;
  const auto line = [&](double x1, double y1, double x2, double y2) {
    gc.StrokeLine(left + x1 * unit, top + y1 * unit, left + x2 * unit,
                  top + y2 * unit);
  };
  const auto letter = [&](const wxString& text, wxFont font, double x,
                          double y) {
    gc.SetFont(font, colour);
    double width = 0;
    double height = 0;
    gc.GetTextExtent(text, &width, &height);
    gc.DrawText(text, left + x * unit - width / 2, top + y * unit - height / 2);
  };
  const auto row = [&](double y) {
    line(6.5, y, 14.5, y);
  };
  wxPen pen(colour, std::max(1, Px(this, 1)));
  pen.SetCap(wxCAP_ROUND);
  gc.SetPen(pen);
  gc.SetBrush(*wxTRANSPARENT_BRUSH);
  if (button.date) {
    gc.DrawRoundedRectangle(left + 2 * unit, top + 3 * unit, 12 * unit,
                            11 * unit, 2 * unit);
    line(2, 6.5, 14, 6.5);
    line(5, 1.5, 5, 4);
    line(11, 1.5, 11, 4);
    return;
  }
  switch (button.format) {
    case Format::kBold:
      letter("B", UiFont(10.5, wxFONTWEIGHT_BOLD), 8, 8);
      break;
    case Format::kItalic:
      letter("I", UiFont(10.5).Italic(), 8, 8);
      break;
    case Format::kBullets:
      gc.SetBrush(wxBrush(colour));
      for (const double y : {3.5, 8.0, 12.5}) {
        row(y);
        gc.DrawEllipse(left + 1.75 * unit, top + (y - 0.75) * unit, 1.5 * unit,
                       1.5 * unit);
      }
      break;
    case Format::kNumbers:
      row(4);
      row(12);
      letter("1", UiFont(6.5, wxFONTWEIGHT_BOLD), 2.5, 4);
      letter("2", UiFont(6.5, wxFONTWEIGHT_BOLD), 2.5, 12);
      break;
    case Format::kTasks:
      gc.DrawRoundedRectangle(left + 2 * unit, top + 2 * unit, 12 * unit,
                              12 * unit, 2.5 * unit);
      line(5, 8.2, 7.2, 10.4);
      line(7.2, 10.4, 11, 5.8);
      break;
    case Format::kQuote:
      line(2.5, 3, 2.5, 13);
      line(6.5, 5, 14, 5);
      line(6.5, 8, 14, 8);
      line(6.5, 11, 11, 11);
      break;
    case Format::kCode:
      line(5, 4, 1.5, 8);
      line(1.5, 8, 5, 12);
      line(11, 4, 14.5, 8);
      line(14.5, 8, 11, 12);
      break;
    case Format::kLink:
      gc.PushState();
      gc.Translate(left + 8 * unit, top + 8 * unit);
      gc.Rotate(-0.785);
      gc.DrawRoundedRectangle(-7.5 * unit, -2.5 * unit, 8.5 * unit, 5 * unit,
                              2.5 * unit);
      gc.DrawRoundedRectangle(-1 * unit, -2.5 * unit, 8.5 * unit, 5 * unit,
                              2.5 * unit);
      gc.PopState();
      break;
    default:
      break;
  }
}

}  // namespace mandua::gui
