#include "desktop/device_rows.h"

#include <wx/control.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include "desktop/icons.h"
#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/theme.h"

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

namespace mandua::gui {
namespace {

constexpr int kRowHeight = 56;
constexpr int kIconSize = 20;

Icon IconOf(DeviceForm form) {
  switch (form) {
    case DeviceForm::kPhone:
      return Icon::kPhone;
    case DeviceForm::kTablet:
      return Icon::kTablet;
    case DeviceForm::kComputer:
      break;
  }
  return Icon::kComputer;
}

}  // namespace

DeviceRows::DeviceRows(wxWindow* parent,
                       std::function<void(const sync::Device&)> rename,
                       std::function<void(const sync::Device&)> remove)
    : wxScrolledCanvas(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                       wxVSCROLL | wxBORDER_NONE | wxWANTS_CHARS),
      rename_(std::move(rename)),
      remove_(std::move(remove)) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  NameIt(this, Tr("Devices"));
  NameRows(this, {[this] {
                    return static_cast<int>(devices_.size());
                  },
                  [this] {
                    return devices_.empty() ? -1 : selected_;
                  },
                  [this](int row) {
                    const auto& device =
                        devices_[static_cast<std::size_t>(row)];
                    return Utf(device.name) + ", " +
                           Utf(sync::DeviceLabel(
                               device, std::chrono::system_clock::now()));
                  }});
  SetFont(UiFont(10));
  // The line around it stays where it is, so nothing is moved on the screen.
  EnableScrolling(false, false);
  SetScrollRate(0, Px(this, kRowHeight / 4));
#ifdef __WXGTK__
  // One that hides would not tell that there is more.
  gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(m_widget),
                                            FALSE);
#endif
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  Bind(wxEVT_KEY_DOWN, &DeviceRows::HandleKey, this);
  const auto repaint = [this](wxFocusEvent& event) {
    Refresh();
    event.Skip();
  };
  Bind(wxEVT_SET_FOCUS, repaint);
  Bind(wxEVT_KILL_FOCUS, repaint);
  Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
    Point(event.GetPosition());
  });
  Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) {
    Point(wxPoint(-1, -1));
  });
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
    SetFocus();
    Select(RowAt(event.GetY()));
  });
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
    Point(event.GetPosition());
    if (pointed_ == selected_) Press(pointed_, word_);
  });
  Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent& event) {
    const int row = RowAt(event.GetY());
    if (WordAt(row, event.GetPosition()) == Word::kNone) {
      Press(row, Word::kRename);
    }
  });
}

void DeviceRows::Show(std::vector<sync::Device> devices, bool can_change,
                      bool can_leave) {
  const auto chosen = selected_ < static_cast<int>(devices_.size())
                          ? devices_[static_cast<std::size_t>(selected_)].id
                          : std::string();
  devices_ = std::move(devices);
  can_change_ = can_change;
  can_leave_ = can_leave;
  const auto at = std::find_if(devices_.begin(), devices_.end(),
                               [&chosen](const sync::Device& device) {
                                 return device.id == chosen;
                               });
  selected_ =
      at == devices_.end() ? 0 : static_cast<int>(at - devices_.begin());
  pointed_ = -1;
  word_ = Word::kNone;
  SetCursor(wxNullCursor);
  SetVirtualSize(-1, HeightOf(static_cast<double>(devices_.size())));
  Refresh();
}

int DeviceRows::HeightOf(double count) const {
  return static_cast<int>(std::lround(count * Px(this, kRowHeight))) + 2;
}

wxRect DeviceRows::RowArea(int row) const {
  const int height = Px(this, kRowHeight);
  int unit = 0;
  GetScrollPixelsPerUnit(nullptr, &unit);
  return {1, 1 + row * height - GetViewStart().y * unit,
          GetClientSize().GetWidth() - 2, height};
}

int DeviceRows::RowAt(int y) const {
  for (int row = 0; row < static_cast<int>(devices_.size()); ++row) {
    const auto area = RowArea(row);
    if (y >= area.y && y < area.y + area.height) return row;
  }
  return -1;
}

wxString DeviceRows::RemovalWord(const sync::Device& device) {
  return device.ours ? Tr("Disconnect...") : Tr("Remove...");
}

bool DeviceRows::Can(int row, Word word) const {
  const bool ours = devices_[static_cast<std::size_t>(row)].ours;
  // Leaving needs nobody else.
  return word == Word::kRemove && ours ? can_leave_ : can_change_;
}

wxRect DeviceRows::Button(int row, Word word) const {
  const auto area = RowArea(row);
  const auto width = [this](const wxString& text) {
    return GetTextExtent(text).GetWidth() + Px(this, 24);
  };
  const int height = Px(this, 32);
  const auto& device = devices_[static_cast<std::size_t>(row)];
  const int removes = width(RemovalWord(device));
  const int top = area.y + (area.height - height) / 2;
  const int right = area.GetRight() - Px(this, 10);
  if (word == Word::kRemove) return {right - removes, top, removes, height};
  // In a column, as this device is always there.
  const int renames = width(Tr("Rename..."));
  const int rest = std::max(width(Tr("Remove...")), width(Tr("Disconnect...")));
  return {right - rest - renames, top, renames, height};
}

DeviceRows::Word DeviceRows::WordAt(int row, const wxPoint& at) const {
  if (row < 0) return Word::kNone;
  for (const auto word : {Word::kRename, Word::kRemove}) {
    if (Can(row, word) && Button(row, word).Contains(at)) return word;
  }
  return Word::kNone;
}

void DeviceRows::Point(const wxPoint& at) {
  int row = RowAt(at.y);
  const auto word = WordAt(row, at);
  if (word == Word::kNone) row = -1;
  if (row == pointed_ && word == word_) return;
  pointed_ = row;
  word_ = word;
  SetCursor(row < 0 ? wxNullCursor : wxCursor(wxCURSOR_HAND));
  Refresh();
}

void DeviceRows::Select(int row) {
  if (row < 0 || row >= static_cast<int>(devices_.size())) return;
  selected_ = row;
  int unit = 0;
  GetScrollPixelsPerUnit(nullptr, &unit);
  const auto area = RowArea(row);
  const int below = area.GetBottom() + 1 - GetClientSize().GetHeight();
  if (area.y < 0) {
    Scroll(-1, row * Px(this, kRowHeight) / unit);
  } else if (below > 0) {
    Scroll(-1, GetViewStart().y + (below + unit - 1) / unit);
  }
  Refresh();
}

void DeviceRows::Press(int row, Word word) {
  if (word == Word::kNone || row < 0 ||
      row >= static_cast<int>(devices_.size()) || !Can(row, word)) {
    return;
  }
  // A copy, as the list may change meanwhile.
  const auto device = devices_[static_cast<std::size_t>(row)];
  if (word == Word::kRename) {
    rename_(device);
  } else {
    remove_(device);
  }
}

void DeviceRows::HandleKey(wxKeyEvent& event) {
  const int last = static_cast<int>(devices_.size()) - 1;
  if (event.HasAnyModifiers() && event.GetKeyCode() != WXK_TAB) {
    return event.Skip();
  }
  switch (event.GetKeyCode()) {
    case WXK_UP:
    case 'K':
      return Select(std::max(selected_ - 1, 0));
    case WXK_DOWN:
    case 'J':
      return Select(std::min(selected_ + 1, last));
    case WXK_HOME:
      return Select(0);
    case WXK_END:
      return Select(last);
    case WXK_RETURN:
    case WXK_NUMPAD_ENTER:
    case WXK_F2:
    case 'R':
      return Press(selected_, Word::kRename);
    case WXK_DELETE:
    case 'D':
      return Press(selected_, Word::kRemove);
    case WXK_TAB:
      Navigate(event.ShiftDown() ? wxNavigationKeyEvent::IsBackward
                                 : wxNavigationKeyEvent::IsForward);
      return;
    default:
      event.Skip();
  }
}

void DeviceRows::Paint() {
  wxAutoBufferedPaintDC buffer(this);
  UseScaleOf(buffer, this);
  buffer.SetBackground(wxBrush(Colours().popup));
  buffer.Clear();
  wxGCDC dc(buffer);
  const wxRect all(GetClientSize());
  const int corner = Px(this, 8);
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(wxBrush(Colours().surface));
  dc.DrawRoundedRectangle(all, corner);
  for (std::size_t row = 0; row < devices_.size(); ++row) {
    const auto area = RowArea(static_cast<int>(row));
    if (area.Intersects(all)) DrawRow(dc, row, area);
  }
  dc.SetPen(wxPen(Colours().border));
  dc.SetBrush(*wxTRANSPARENT_BRUSH);
  dc.DrawRoundedRectangle(all, corner);
  TellRow(this);
}

void DeviceRows::DrawRow(wxDC& dc, std::size_t row, const wxRect& area) const {
  const auto& device = devices_[row];
  if (static_cast<int>(row) == selected_) {
    wxRect pill = area;
    pill.Deflate(Px(this, 4));
    dc.SetBrush(wxBrush(Colours().row));
    dc.SetPen(HasFocus() ? wxPen(Colours().accent) : *wxTRANSPARENT_PEN);
    dc.DrawRoundedRectangle(pill, Px(this, 6));
  }
  if (row > 0) {
    dc.SetPen(wxPen(Colours().border));
    dc.DrawLine(area.x, area.y, area.GetRight() + 1, area.y);
  }
  const int side = Px(this, kIconSize);
  const wxRect icon(area.x + Px(this, 16), area.y, side, area.height);
  DrawIcon(dc, this, IconOf(device.form), icon,
           device.ours ? Colours().accent : Colours().muted, kIconSize);

  const int at = static_cast<int>(row);
  const auto button = Button(at, Word::kRename);
  const int left = icon.GetRight() + 1 + Px(this, 14);
  const int room = std::max(button.x - Px(this, 8) - left, 1);
  const wxFont bold = UiFont(10, wxFONTWEIGHT_BOLD);
  const wxFont small = UiFont(9.5);
  dc.SetFont(small);
  const int below = dc.GetCharHeight();
  dc.SetFont(bold);
  const int gap = Px(this, 2);
  const int top = area.y + (area.height - dc.GetCharHeight() - gap - below) / 2;
  dc.SetTextForeground(Colours().bright);
  dc.DrawText(wxControl::Ellipsize(Utf(device.name), dc, wxELLIPSIZE_END, room),
              left, top);
  const int second = top + dc.GetCharHeight() + gap;
  dc.SetFont(small);
  dc.SetTextForeground(Colours().muted);
  dc.DrawText(
      wxControl::Ellipsize(
          Utf(sync::DeviceLabel(device, std::chrono::system_clock::now())), dc,
          wxELLIPSIZE_END, room),
      left, second);

  dc.SetFont(UiFont(10));
  const auto word = [&](Word which, const wxString& text) {
    const auto place = Button(at, which);
    if (at == pointed_ && which == word_) {
      dc.SetPen(wxPen(Colours().outline));
      dc.SetBrush(wxBrush(Colours().raised));
      dc.DrawRoundedRectangle(place, Px(this, 8));
    }
    dc.SetTextForeground(Can(at, which) ? Colours().text : Colours().muted);
    dc.DrawLabel(text, place, wxALIGN_CENTRE);
  };
  word(Word::kRename, Tr("Rename..."));
  word(Word::kRemove, RemovalWord(device));
}

}  // namespace mandua::gui
