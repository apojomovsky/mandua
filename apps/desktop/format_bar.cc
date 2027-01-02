#include "desktop/format_bar.h"

#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
#include <wx/menu.h>

#include <algorithm>
#include <utility>

#include "desktop/icons.h"
#include "desktop/language.h"
#include "desktop/popup.h"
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
      {Format::kBold, Mark("Bold"), CommandId::kBold, Icon::kBold},
      {Format::kItalic, Mark("Italic"), CommandId::kItalic, Icon::kItalic},
      {Format::kText, nullptr},
      {Format::kBullets, Mark("Bulleted list"), CommandId::kBullets,
       Icon::kBullets},
      {Format::kNumbers, Mark("Numbered list"), CommandId::kNumbers,
       Icon::kNumbers},
      {Format::kTasks, Mark("Checklist"), CommandId::kTasks, Icon::kTasks},
      {Format::kText, Mark("Set date"), CommandId::kSetDate, Icon::kCalendar,
       &FormatBar::set_date_},
      {Format::kText, nullptr},
      {Format::kQuote, Mark("Quote"), CommandId::kQuote, Icon::kQuote},
      {Format::kCode, Mark("Code"), CommandId::kCode, Icon::kCode},
      {Format::kLink, Mark("Link"), CommandId::kLink, Icon::kLink},
      {Format::kText, Mark("Table"), CommandId::kTable, Icon::kTable,
       &FormatBar::table_},
      {Format::kText, Mark("Insert File"), CommandId::kInsertFile,
       Icon::kAttach, &FormatBar::file_},
  };
  return buttons;
}

FormatBar::FormatBar(wxWindow* parent, std::function<void(Format)> apply,
                     std::function<void()> set_date,
                     std::function<void()> table, std::function<void()> file)
    : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
               wxBORDER_NONE),
      apply_(std::move(apply)),
      set_date_(std::move(set_date)),
      table_(std::move(table)),
      file_(std::move(file)) {
  // GTK would stop at it.
  SetCanFocus(false);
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
      SetToolTip(TipOf(Buttons()[static_cast<std::size_t>(index)]));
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
      button.ask != nullptr ? (this->*button.ask)() : apply_(button.format);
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

void FormatBar::SetFormats(std::vector<Format> formats) {
  if (formats == formats_) return;
  formats_ = std::move(formats);
  Refresh();
}

wxString FormatBar::TipOf(const Button& button) {
  wxString tip = Tr(button.tip);
  // Each style has a key of its own.
  const wxString keys = &button == &Buttons().front()
                            ? wxString()
                            : wxString(CommandKeys(button.command));
  if (!keys.empty()) tip += " (" + keys + ")";
  return tip;
}

bool FormatBar::On(const Button& button) const {
  return button.ask == nullptr && button.format != Format::kText &&
         std::find(formats_.begin(), formats_.end(), button.format) !=
             formats_.end();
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
  const MenuOpen open;
  PopupMenu(&menu, wxPoint(Area(0).x, Area(0).GetBottom()));
}

void FormatBar::Paint() {
  wxAutoBufferedPaintDC dc(this);
  UseScaleOf(dc, this);
  const Theme& colours = Colours();
  dc.SetBackground(wxBrush(colours.surface));
  dc.Clear();
  if (!active_) return;
  wxGCDC smooth(dc);
  for (std::size_t i = 0; i < Buttons().size(); ++i) {
    const wxRect area = Area(i);
    smooth.SetPen(*wxTRANSPARENT_PEN);
    if (Buttons()[i].tip == nullptr) {
      smooth.SetBrush(wxBrush(colours.border));
      smooth.DrawRectangle(area.x + area.width / 2, area.y + Px(this, 5), 1,
                           area.height - 2 * Px(this, 5));
      continue;
    }
    const bool hovered = static_cast<int>(i) == hovered_;
    const bool on = On(Buttons()[i]);
    if (hovered || on) {
      smooth.SetBrush(wxBrush(on ? colours.row : colours.raised));
      smooth.DrawRoundedRectangle(area, Px(this, 6));
    }
    const wxColour& colour = on        ? colours.accent
                             : hovered ? colours.bright
                                       : colours.muted;
    if (i > 0) {
      DrawIcon(smooth, this, Buttons()[i].icon, area, colour);
      continue;
    }
    smooth.SetFont(GetFont());
    smooth.SetTextForeground(colour);
    smooth.DrawText(NameOf(style_), area.x + Px(this, 8),
                    area.y + (area.height - smooth.GetCharHeight()) / 2);
    const int side = Px(this, 24);
    DrawIcon(smooth, this, Icon::kDown,
             wxRect(area.GetRight() - side, area.y, side, area.height), colour,
             14);
  }
}

}  // namespace mandua::gui
