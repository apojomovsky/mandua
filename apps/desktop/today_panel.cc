#include "desktop/today_panel.h"

#include <wx/control.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "desktop/language.h"
#include "desktop/marks.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

using Kind = TodayRow::Kind;

constexpr int kTickWidth = 30;

}  // namespace

TodayPanel::TodayPanel(wxWindow* parent, const Settings& settings,
                       Handlers handlers)
    : wxPanel(parent),
      settings_(settings),
      handlers_(std::move(handlers)),
      add_(new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                          wxTE_PROCESS_ENTER)),
      list_(new wxScrolledCanvas(this, wxID_ANY, wxDefaultPosition,
                                 wxDefaultSize, wxBORDER_NONE | wxWANTS_CHARS)),
      glide_(std::make_unique<Glide>(list_, ScrolledTarget(list_, [this] {
                                       list_->Refresh();
                                     }))) {
  list_->SetBackgroundStyle(wxBG_STYLE_PAINT);
  list_->SetScrollRate(0, 1);
  add_->SetHint(Tr("Add a task, such as Pay rent friday 9pm"));
  add_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) {
    if (handlers_.add(add_->GetValue().utf8_string())) add_->Clear();
  });
  add_->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& event) {
    if (event.GetKeyCode() == WXK_DOWN) {
      Focus();
    } else {
      event.Skip();
    }
  });
  Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& event) {
    if (event.GetKeyCode() != WXK_ESCAPE) return event.Skip();
    if (add_->HasFocus() && !add_->IsEmpty()) return add_->Clear();
    handlers_.leave();
  });
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    event.Skip();
    Arrange();
  });
  list_->Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  list_->Bind(wxEVT_KEY_DOWN, &TodayPanel::HandleKey, this);
  for (const auto& type : {wxEVT_SET_FOCUS, wxEVT_KILL_FOCUS}) {
    list_->Bind(type, [this](wxFocusEvent& event) {
      event.Skip();
      list_->Refresh();
    });
  }
  list_->Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
    const int row = RowAt(event.GetY());
    if (row != hover_) list_->Refresh();
    hover_ = row;
    const Spot spot = SpotAt(event.GetPosition());
    list_->SetCursor(spot == Spot::kNone ? wxNullCursor
                                         : wxCursor(wxCURSOR_HAND));
  });
  list_->Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) {
    hover_ = -1;
    list_->Refresh();
  });
  list_->Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
    list_->SetFocus();
    const int row = RowAt(event.GetY());
    const Spot spot = SpotAt(event.GetPosition());
    if (spot == Spot::kNone) return;
    Select(row);
    // The rows may be replaced, not while the click is being handled.
    CallAfter([this, row, spot] {
      if (!Selectable(row)) return;
      const auto index = static_cast<std::size_t>(row);
      if (spot == Spot::kTick) {
        handlers_.tick(index);
      } else if (spot == Spot::kDate) {
        handlers_.move(index);
      } else {
        Activate(row);
      }
    });
  });
  Restyle();
}

void TodayPanel::Restyle() {
  SetBackgroundColour(Colours().surface);
  add_->SetFont(UiFont(11));
  list_->SetFont(UiFont(11));
  Measure();
  Arrange();
  list_->Refresh();
}

void TodayPanel::Arrange() {
  const wxRect column = Column();
  const int top = Px(this, 24);
  const int height = add_->GetBestSize().GetHeight();
  add_->SetSize(column.x, top, column.width, height);
  const int below = top + height + Px(this, 10);
  list_->SetSize(0, below, GetClientSize().GetWidth(),
                 std::max(0, GetClientSize().GetHeight() - below));
  list_->Refresh();
}

wxRect TodayPanel::Column() const {
  const int width = GetClientSize().GetWidth();
  const int left =
      std::max(Px(this, 24), (width - Px(this, settings_.line_width)) / 2);
  return {left, 0, std::max(0, width - 2 * left), 0};
}

int TodayPanel::RowHeight() const {
  return Px(this, 34);
}

void TodayPanel::Measure() {
  when_width_ = 0;
  for (const auto& row : rows_) {
    if (row.kind != Kind::kTask) continue;
    when_width_ = std::max(when_width_, list_->GetTextExtent(Utf(row.when)).x);
  }
  list_->SetVirtualSize(
      1, static_cast<int>(rows_.size()) * RowHeight() + Px(this, 20));
}

void TodayPanel::SetRows(const std::vector<TodayRow>& rows) {
  const auto same = [](const TodayRow& one, const TodayRow& other) {
    return one.kind == other.kind && one.title == other.title &&
           one.task.id == other.task.id;
  };
  int now = -1;
  if (Selectable(selected_)) {
    const auto& old = rows_[static_cast<std::size_t>(selected_)];
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
      if (!same(rows[static_cast<std::size_t>(i)], old)) continue;
      if (now < 0 || std::abs(i - selected_) < std::abs(now - selected_)) {
        now = i;
      }
    }
  }
  rows_ = rows;
  const int before = std::exchange(selected_, now);
  hover_ = -1;
  if (now < 0) {
    // The one that took its place, or the first.
    const int count = static_cast<int>(rows_.size());
    selected_ = std::clamp(before, 0, std::max(0, count - 1)) - 1;
    Step(1);
  }
  Measure();
  list_->Refresh();
}

std::optional<std::size_t> TodayPanel::Current() const {
  if (!Selectable(selected_)) return std::nullopt;
  const auto row = static_cast<std::size_t>(selected_);
  if (rows_[row].kind != Kind::kTask) return std::nullopt;
  return row;
}

void TodayPanel::Focus() {
  list_->SetFocus();
}

bool TodayPanel::Selectable(int row) const {
  if (row < 0 || row >= static_cast<int>(rows_.size())) return false;
  const Kind kind = rows_[static_cast<std::size_t>(row)].kind;
  return kind == Kind::kTask || kind == Kind::kFold;
}

void TodayPanel::Select(int row) {
  if (!Selectable(row)) return;
  selected_ = row;
  glide_->Stop();
  // With the heading over the first one.
  const int first = row == 1 ? 0 : row;
  const int top = first * RowHeight();
  const int bottom = (row + 1) * RowHeight() - list_->GetClientSize().y;
  const int now = list_->GetViewStart().y;
  if (top < now) {
    list_->Scroll(0, top);
  } else if (bottom > now) {
    list_->Scroll(0, bottom);
  }
  list_->Refresh();
}

void TodayPanel::Step(int delta) {
  const int count = static_cast<int>(rows_.size());
  for (int row = selected_ + delta; row >= 0 && row < count; row += delta) {
    if (Selectable(row)) return Select(row);
  }
  if (Selectable(selected_)) return;
  // None that way.
  selected_ = -1;
  for (int row = count - 1; row >= 0; --row) {
    if (Selectable(row)) return Select(row);
  }
}

void TodayPanel::Activate(int row) {
  if (!Selectable(row)) return;
  if (rows_[static_cast<std::size_t>(row)].kind == Kind::kFold) {
    handlers_.fold();
  } else {
    handlers_.open(static_cast<std::size_t>(row));
  }
}

void TodayPanel::HandleKey(wxKeyEvent& event) {
  const auto current = Current();
  switch (event.GetKeyCode()) {
    case WXK_UP:
      // From the first one to the field over it.
      if (selected_ <= 1) return add_->SetFocus();
      return Step(-1);
    case WXK_DOWN:
      return Step(1);
    case WXK_HOME:
      selected_ = -1;
      return Step(1);
    case WXK_END:
      selected_ = static_cast<int>(rows_.size());
      return Step(-1);
    case WXK_SPACE:
      if (current) return handlers_.tick(*current);
      return Activate(selected_);
    case WXK_RETURN:
    case WXK_NUMPAD_ENTER:
      return Activate(selected_);
    case WXK_TAB:
      return add_->SetFocus();
    case 'Z':
      if (event.GetModifiers() == wxMOD_CONTROL) return handlers_.undo();
      return event.Skip();
    default:
      event.Skip();
  }
}

int TodayPanel::RowAt(int y) const {
  const int row = (list_->GetViewStart().y + y) / RowHeight();
  return y >= 0 && Selectable(row) ? row : -1;
}

int TodayPanel::WhenRight() const {
  const wxRect column = Column();
  return column.GetRight() - std::min(Px(this, 190), column.width / 4);
}

TodayPanel::Spot TodayPanel::SpotAt(const wxPoint& point) const {
  const int row = RowAt(point.y);
  const wxRect column = Column();
  if (row < 0 || point.x < column.x || point.x > column.GetRight()) {
    return Spot::kNone;
  }
  if (rows_[static_cast<std::size_t>(row)].kind == Kind::kFold) {
    return Spot::kRow;
  }
  if (point.x < column.x + Px(this, kTickWidth)) return Spot::kTick;
  const int right = WhenRight();
  const int width = std::max(when_width_, Px(this, 40));
  if (point.x >= right - width && point.x <= right) return Spot::kDate;
  return Spot::kRow;
}

void TodayPanel::Paint() {
  wxAutoBufferedPaintDC buffer(list_);
  buffer.SetBackground(wxBrush(Colours().surface));
  buffer.Clear();
  wxGCDC dc(buffer);
  dc.SetFont(list_->GetFont());
  const int height = RowHeight();
  const int start = list_->GetViewStart().y;
  const int count = static_cast<int>(rows_.size());
  for (int row = start / height; row < count; ++row) {
    const int top = row * height - start;
    if (top >= list_->GetClientSize().GetHeight()) break;
    DrawRow(dc, *dc.GetGraphicsContext(), row, top);
  }
}

void TodayPanel::DrawRow(wxDC& dc, wxGraphicsContext& gc, int index, int top) {
  const Theme& colours = Colours();
  const TodayRow& row = rows_[static_cast<std::size_t>(index)];
  const wxRect column = Column();
  const int height = RowHeight();
  const int text_top = top + (height - dc.GetCharHeight()) / 2;
  const bool selected = index == selected_;
  const auto write = [&](const wxString& text, int left, int right,
                         const wxColour& colour) {
    const wxString shown = wxControl::Ellipsize(text, dc, wxELLIPSIZE_END,
                                                std::max(0, right - left));
    dc.SetTextForeground(colour);
    dc.DrawText(shown, left, text_top);
    return dc.GetTextExtent(shown).x;
  };
  if (row.kind == Kind::kHeading) {
    dc.SetFont(UiFont(11, wxFONTWEIGHT_BOLD));
    write(Utf(row.title), column.x, column.GetRight(), colours.bright);
    dc.SetFont(list_->GetFont());
    return;
  }
  const int left = column.x + Px(this, kTickWidth);
  if (row.kind == Kind::kRemark) {
    write(Utf(row.title), left, column.GetRight(), colours.muted);
    return;
  }
  if (selected || index == hover_) {
    wxRect pill(column.x, top, column.width, height);
    pill.Inflate(Px(this, 8), -Px(this, 1));
    dc.SetBrush(wxBrush(selected ? colours.selection : colours.raised));
    dc.SetPen(selected && list_->HasFocus() ? wxPen(colours.accent)
                                            : *wxTRANSPARENT_PEN);
    dc.DrawRoundedRectangle(pill, Px(this, 6));
  }
  const wxColour& muted = selected ? colours.text : colours.muted;
  if (row.kind == Kind::kFold) {
    const int x = column.x + Px(this, 6);
    const int y = top + height / 2;
    const int size = Px(this, 4);
    dc.SetPen(wxPen(colours.muted, Px(this, 2)));
    if (row.open) {
      dc.DrawLine(x, y - size / 2, x + size, y + size / 2);
      dc.DrawLine(x + size, y + size / 2, x + 2 * size, y - size / 2);
    } else {
      dc.DrawLine(x + size / 2, y - size, x + 3 * size / 2, y);
      dc.DrawLine(x + 3 * size / 2, y, x + size / 2, y + size);
    }
    const int width =
        write(Utf(row.title), left, column.GetRight(), colours.bright);
    write(Utf(row.when), left + width + Px(this, 12), column.GetRight(), muted);
    return;
  }
  const bool done = row.task.task.done;
  DrawTask(gc, list_, {column.x, top, Px(this, 22), height}, done);
  const int when_right = WhenRight();
  const int title_right = when_right - when_width_ - Px(this, 16);
  const int width =
      write(Utf(row.title), left, title_right, done ? muted : colours.text);
  if (done) {
    dc.SetPen(wxPen(muted));
    const int middle = text_top + dc.GetCharHeight() / 2;
    dc.DrawLine(left, middle, left + width, middle);
  }
  const wxString when = Utf(row.when);
  write(when, when_right - dc.GetTextExtent(when).x, when_right,
        row.overdue ? colours.warning : muted);
  write(Utf(row.note), when_right + Px(this, 16), column.GetRight(), muted);
}

}  // namespace mandua::gui
