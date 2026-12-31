#include "desktop/board_panel.h"

#include <wx/button.h>
#include <wx/control.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "desktop/icons.h"
#include "desktop/language.h"
#include "desktop/marks.h"
#include "desktop/names.h"
#include "desktop/theme.h"

namespace mandua::gui {
namespace {

using Kind = TaskRow::Kind;

constexpr int kTickWidth = 30;
constexpr int kHomeWidth = 1040;
// Less than this has one column.
constexpr int kTwoColumns = 760;

}  // namespace

namespace {

// What a row shows, for who hears it.
wxString Spoken(const TaskRow& row) {
  wxString all = Utf(row.title);
  const auto add = [&all](const wxString& more) {
    if (!more.empty()) all += ", " + more;
  };
  if (row.kind == Kind::kContinue) all = Tr("Continue:") + " " + all;
  if (row.kind == Kind::kFold) add(row.open ? Tr("Expanded") : Tr("Collapsed"));
  wxString when = Utf(row.when);
  if (row.kind == Kind::kTask) {
    add(row.task.task.done ? Tr("Done") : Tr("To do"));
    // Red says it on the screen, and its text may say it already.
    const wxString late = Tr("Overdue {0}", "");
    if (row.overdue && !when.StartsWith(late.Strip())) {
      when = Tr("Overdue {0}", when);
    }
  }
  add(when);
  add(Utf(row.steps));
  add(Utf(row.note));
  return all;
}

}  // namespace

BoardPanel::BoardPanel(wxWindow* parent, const Settings& settings,
                       Handlers handlers)
    : wxPanel(parent),
      settings_(settings),
      handlers_(std::move(handlers)),
      add_(new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                          wxTE_PROCESS_ENTER)),
      note_(new wxButton(this, wxID_ANY, Tr("New Note"))),
      list_(new wxScrolledCanvas(this, wxID_ANY, wxDefaultPosition,
                                 wxDefaultSize, wxBORDER_NONE | wxWANTS_CHARS)),
      card_(new TaskCard(list_, handlers_.card)),
      welcome_room_(new wxScrolledWindow(this, wxID_ANY)),
      welcome_(new WelcomePanel(welcome_room_, handlers_.welcome)),
      masthead_(this),
      glide_(std::make_unique<Glide>(list_, ScrolledTarget(list_, [this] {
                                       list_->Refresh();
                                     }))) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  list_->SetBackgroundStyle(wxBG_STYLE_PAINT);
  NameIt(list_, Tr("Tasks"));
  NameRows(list_,
           {[this] {
              return static_cast<int>(content_.rows.size());
            },
            [this] {
              return Selectable(selected_) ? selected_ : -1;
            },
            [this](int row) {
              return Spoken(content_.rows[static_cast<std::size_t>(row)]);
            }});
  list_->SetScrollRate(0, 1);
  welcome_room_->SetScrollRate(0, 10);
  welcome_room_->Bind(wxEVT_CHILD_FOCUS, [this](wxChildFocusEvent& event) {
    // wxWidgets would go to the card, and not to the button in it.
    ShowInWelcome(event.GetWindow());
  });
  welcome_room_->Hide();
  add_->SetHint(Tr("Add a task, such as Pay rent friday 9pm"));
  NameIt(add_, Tr("Add a task, such as Pay rent friday 9pm"));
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
  note_->SetToolTip("Ctrl+N");
  note_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    handlers_.new_note();
  });
  Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& event) {
    if (event.GetKeyCode() != WXK_ESCAPE) return event.Skip();
    if (add_->HasFocus() && !add_->IsEmpty()) return add_->Clear();
    handlers_.leave();
  });
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    PaintTop();
  });
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    event.Skip();
    // It comes with the same size too, when something in it changes.
    const wxSize size = GetClientSize();
    Arrange(/*choose=*/size != std::exchange(size_, size));
  });
  list_->Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  list_->Bind(wxEVT_KEY_DOWN, &BoardPanel::HandleKey, this);
  for (const auto& type : {wxEVT_SET_FOCUS, wxEVT_KILL_FOCUS}) {
    list_->Bind(type, [this](wxFocusEvent& event) {
      event.Skip();
      list_->Refresh();
    });
  }
  list_->Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
    const int row = RowAt(event.GetPosition());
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
    Click(event);
  });
  list_->Bind(wxEVT_RIGHT_DOWN, [this](wxMouseEvent& event) {
    list_->SetFocus();
    const int row = RowAt(event.GetPosition());
    if (row < 0) return;
    Select(row);
    CallAfter([this, row] {
      if (Selectable(row)) handlers_.menu(static_cast<std::size_t>(row));
    });
  });
  list_->Bind(wxEVT_CONTEXT_MENU, [this](wxContextMenuEvent& event) {
    // That of the mouse was already seen to.
    if (event.GetPosition() != wxDefaultPosition) return;
    if (!Selectable(selected_)) return;
    // Selecting it again brings it into sight.
    Select(selected_);
    const auto row = static_cast<std::size_t>(selected_);
    const wxRect& place = places_[row];
    menu_place_ = list_->ClientToScreen(
        wxPoint(place.x + Px(this, kTickWidth),
                place.GetBottom() + 1 - list_->GetViewStart().y));
    handlers_.menu(row);
    menu_place_ = wxDefaultPosition;
  });
  Restyle();
}

void BoardPanel::Click(const wxMouseEvent& event) {
  list_->SetFocus();
  const int row = RowAt(event.GetPosition());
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
      handlers_.open(index);
    }
  });
}

void BoardPanel::Restyle() {
  SetBackgroundColour(Colours().surface);
  add_->SetFont(UiFont(11));
  note_->SetFont(UiFont(10.5));
  list_->SetFont(UiFont(11));
  card_->Restyle();
  masthead_.Restyle();
  Arrange(/*choose=*/true);
  Refresh();
}

void BoardPanel::Arrange(bool choose) {
  const wxRect column = Column();
  const int gap = Px(this, 12);
  const int height = add_->GetBestSize().GetHeight();
  const int rows = Measure();
  const int needed = content_.welcome ? welcome_->Fit(column.width) : 0;
  if (choose) {
    masthead_.Choose(
        GetClientSize().GetHeight(),
        height + gap + (content_.welcome ? needed + 2 * gap : rows));
  }
  const int top = content_.home ? masthead_.Height() : Px(this, 78);
  int width = column.width;
  note_->Show(content_.home);
  if (content_.home) {
    const int button = note_->GetBestSize().GetWidth();
    note_->SetSize(column.GetRight() + 1 - button, top, button, height);
    width -= button + gap;
  }
  add_->SetSize(column.x, top, std::max(0, width), height);
  const int below = top + height + gap;
  list_->SetSize(0, below, GetClientSize().GetWidth(),
                 std::max(0, GetClientSize().GetHeight() - below));
  list_->Show(!content_.welcome);
  welcome_room_->Show(content_.welcome);
  if (content_.welcome) {
    welcome_room_->SetBackgroundColour(Colours().surface);
    welcome_room_->SetSize(
        0, below + gap, GetClientSize().GetWidth(),
        std::max(0, GetClientSize().GetHeight() - below - gap));
    welcome_room_->SetVirtualSize(1, needed + gap);
    const auto at = welcome_room_->CalcScrolledPosition({column.x, 0});
    welcome_->SetSize(wxRect(at, wxSize(column.width, needed)));
  }
  Refresh();
}

void BoardPanel::ShowInWelcome(const wxWindow* button) {
  const int top = welcome_room_->ScreenToClient(button->GetScreenPosition()).y;
  const int room = welcome_room_->GetClientSize().GetHeight();
  const int margin = Px(this, 12);
  const int bottom = top + button->GetSize().GetHeight() + margin;
  int step = 0;
  welcome_room_->GetScrollPixelsPerUnit(nullptr, &step);
  const int now = welcome_room_->GetViewStart().y;
  if (top < margin) {
    welcome_room_->Scroll(0, now + (top - margin) / step);
  } else if (bottom > room) {
    welcome_room_->Scroll(0, now + (bottom - room + step - 1) / step);
  }
}

wxRect BoardPanel::Column() const {
  const int width = GetClientSize().GetWidth();
  const int wanted = content_.home ? kHomeWidth : settings_.line_width;
  const int left = std::max(Px(this, 24), (width - Px(this, wanted)) / 2);
  return {left, 0, std::max(0, width - 2 * left), 0};
}

int BoardPanel::Measure() {
  const wxRect column = Column();
  const int height = Px(this, 34);
  // Two columns only while there are recent notes to fill the second.
  const bool notes = std::any_of(content_.rows.begin(), content_.rows.end(),
                                 [](const TaskRow& row) {
                                   return row.kind == Kind::kNote;
                                 });
  columns_ = content_.home && notes && column.width >= Px(this, kTwoColumns);
  const int gap = Px(this, 44);
  const int left_width = columns_ ? (column.width - gap) * 4 / 7 : column.width;
  wxRect side(column.x, 0, left_width, height);
  int top = 0;
  int bottom = 0;
  when_width_ = 0;
  names_ = false;
  places_.clear();
  const auto& rows = content_.rows;
  for (std::size_t i = 0; i < rows.size(); ++i) {
    const TaskRow& row = rows[i];
    wxRect place = side;
    if (row.kind == Kind::kContinue) {
      place = {column.x, side.y, column.width, Px(this, 48)};
      top = place.GetBottom() + Px(this, 12);
    }
    if (row.kind == Kind::kHeading) {
      if (columns_ && i + 1 < rows.size() && rows[i + 1].kind == Kind::kNote) {
        side = {column.x + left_width + gap, top,
                column.width - left_width - gap, height};
      }
      if (side.y > top) side.y += Px(this, 12);
      place = side;
    }
    if (row.kind == Kind::kTask) {
      names_ = names_ || !row.note.empty();
      when_width_ =
          std::max(when_width_, list_->GetTextExtent(Utf(row.when)).x);
    }
    places_.push_back(place);
    side.y = row.kind == Kind::kContinue ? top : place.GetBottom() + 1;
    if (content_.open == i) {
      const int gap_below = Px(this, 8);
      card_place_ = {place.x, side.y, place.width, card_->Fit(place.width)};
      side.y += card_place_.height + gap_below;
    }
    bottom = std::max(bottom, side.y);
  }
  bottom += Px(this, 20);
  list_->SetVirtualSize(1, bottom);
  PlaceCard();
  list_->Refresh();
  return bottom;
}

void BoardPanel::PlaceCard() {
  if (!content_.open) return;
  const auto at = list_->CalcScrolledPosition(card_place_.GetPosition());
  card_->SetSize(wxRect(at, card_place_.GetSize()));
}

void BoardPanel::ShowCard() {
  if (!content_.open) return;
  const int now = list_->GetViewStart().y;
  const int room = list_->GetClientSize().GetHeight();
  const wxRect& row = places_[*content_.open];
  const int bottom = card_place_.GetBottom() + 1;
  // All of it, or as much as fits below its row.
  if (row.y < now || bottom - row.y > room) {
    list_->Scroll(0, row.y);
  } else if (bottom > now + room) {
    list_->Scroll(0, bottom - room);
  }
}

void BoardPanel::Show(Content content, bool stay) {
  const auto same = [](const TaskRow& one, const TaskRow& other) {
    return one.kind == other.kind && one.title == other.title &&
           one.task.id == other.task.id;
  };
  int now = -1;
  if (stay && Selectable(selected_)) {
    const auto& old = content_.rows[static_cast<std::size_t>(selected_)];
    for (int i = 0; i < static_cast<int>(content.rows.size()); ++i) {
      if (!same(content.rows[static_cast<std::size_t>(i)], old)) continue;
      if (now < 0 || std::abs(i - selected_) < std::abs(now - selected_)) {
        now = i;
      }
    }
  }
  if (content.open) now = static_cast<int>(*content.open);
  const bool unfolds = content.open.has_value() && !content_.open;
  const bool opens = !stay || content.home != content_.home;
  const bool other = opens || content.welcome != content_.welcome;
  content_ = std::move(content);
  const int before = std::exchange(selected_, now);
  hover_ = -1;
  if (other) {
    Arrange(/*choose=*/opens);
  } else {
    Measure();
  }
  if (!stay) {
    glide_->Stop();
    list_->Scroll(0, 0);
  }
  if (now < 0) {
    // The one that took its place, or the first.
    const int count = static_cast<int>(content_.rows.size());
    selected_ = stay ? std::clamp(before, 0, std::max(0, count - 1)) - 1 : -1;
    Step(1);
  }
  if (unfolds) ShowCard();
  Refresh();
}

std::optional<std::size_t> BoardPanel::Current() const {
  if (!Selectable(selected_)) return std::nullopt;
  const auto row = static_cast<std::size_t>(selected_);
  if (content_.rows[row].kind != Kind::kTask) return std::nullopt;
  return row;
}

void BoardPanel::Focus() {
  // In the field, what to write in it would no longer be seen.
  if (content_.welcome) return welcome_->Focus();
  list_->SetFocus();
}

bool BoardPanel::Selectable(int row) const {
  return row >= 0 && row < static_cast<int>(content_.rows.size()) &&
         content_.rows[static_cast<std::size_t>(row)].Acts();
}

void BoardPanel::Select(int row) {
  if (!Selectable(row)) return;
  selected_ = row;
  glide_->Stop();
  const wxRect& place = places_[static_cast<std::size_t>(row)];
  // With the heading over it, which has no other way to show.
  const bool first = row > 0 && !Selectable(row - 1);
  const int top =
      first ? places_[static_cast<std::size_t>(row - 1)].y : place.y;
  const int bottom = place.GetBottom() + 1 - list_->GetClientSize().y;
  const int now = list_->GetViewStart().y;
  if (top < now) {
    list_->Scroll(0, top);
  } else if (bottom > now) {
    list_->Scroll(0, bottom);
  }
  list_->Refresh();
}

void BoardPanel::Step(int delta) {
  const int count = static_cast<int>(content_.rows.size());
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

// To the row beside this one in the other column.
void BoardPanel::Across(int side) {
  if (!columns_ || !Selectable(selected_)) return;
  const wxRect& from = places_[static_cast<std::size_t>(selected_)];
  int best = -1;
  int nearest = 0;
  for (int row = 0; row < static_cast<int>(places_.size()); ++row) {
    const wxRect& to = places_[static_cast<std::size_t>(row)];
    if (!Selectable(row) || (to.x - from.x) * side <= 0) continue;
    const int distance = std::abs(to.y - from.y);
    if (best < 0 || distance < nearest) {
      best = row;
      nearest = distance;
    }
  }
  Select(best);
}

void BoardPanel::HandleKey(wxKeyEvent& event) {
  // Those that an open task has no use for come here too.
  if (!list_->HasFocus()) return event.Skip();
  const auto current = Current();
  const int key = event.GetKeyCode();
  const auto open = [this] {
    if (Selectable(selected_)) {
      handlers_.open(static_cast<std::size_t>(selected_));
    }
  };
  switch (key) {
    case WXK_UP: {
      const int before = selected_;
      Step(-1);
      // From the first one to the field over it.
      if (selected_ == before) add_->SetFocus();
      return;
    }
    case WXK_DOWN:
      return Step(1);
    case WXK_LEFT:
    case WXK_RIGHT: {
      if (event.HasAnyModifiers()) return event.Skip();
      const int side = key == WXK_RIGHT ? 1 : -1;
      return content_.home ? Across(side) : handlers_.step(side);
    }
    case WXK_HOME:
      if (event.HasAnyModifiers()) return event.Skip();
      selected_ = -1;
      return Step(1);
    case WXK_END:
      selected_ = static_cast<int>(content_.rows.size());
      return Step(-1);
    case WXK_SPACE:
      return current ? handlers_.tick(*current) : open();
    case WXK_RETURN:
    case WXK_NUMPAD_ENTER:
      if (event.GetModifiers() == wxMOD_CONTROL && current) {
        handlers_.letter('O');
        return;
      }
      return open();
    case WXK_DELETE:
      return handlers_.remove();
    case WXK_TAB:
      if (event.ShiftDown() && content_.home) return note_->SetFocus();
      return add_->SetFocus();
    default:
      break;
  }
  if (key == 'Z' && event.GetModifiers() == wxMOD_CONTROL) {
    return handlers_.undo();
  }
  const bool plain = event.GetModifiers() == wxMOD_NONE;
  if (plain && key == WXK_F2 && handlers_.letter('R')) return;
  if (plain && key >= 'A' && key <= 'Z' &&
      handlers_.letter(static_cast<char>(key))) {
    return;
  }
  event.Skip();
}

int BoardPanel::RowAt(const wxPoint& point) const {
  const wxPoint inside(point.x, point.y + list_->GetViewStart().y);
  for (std::size_t i = 0; i < places_.size(); ++i) {
    wxRect place = places_[i];
    place.Inflate(Px(this, 8), 0);
    if (place.Contains(inside)) {
      return Selectable(static_cast<int>(i)) ? static_cast<int>(i) : -1;
    }
  }
  return -1;
}

int BoardPanel::WhenRight(const wxRect& row) const {
  if (!names_) return row.GetRight();
  return row.GetRight() - std::min(Px(this, 190), row.width / 4);
}

BoardPanel::Spot BoardPanel::SpotAt(const wxPoint& point) const {
  const int row = RowAt(point);
  if (row < 0) return Spot::kNone;
  const auto index = static_cast<std::size_t>(row);
  if (content_.rows[index].kind != Kind::kTask) return Spot::kRow;
  const wxRect& place = places_[index];
  if (point.x < place.x + Px(this, kTickWidth)) return Spot::kTick;
  const int right = WhenRight(place);
  const int width = std::max(when_width_, Px(this, 40));
  if (point.x >= right - width && point.x <= right) return Spot::kDate;
  return Spot::kRow;
}

void BoardPanel::PaintTop() {
  wxAutoBufferedPaintDC dc(this);
  UseScaleOf(dc, this);
  const Theme& colours = Colours();
  dc.SetBackground(wxBrush(colours.surface));
  dc.Clear();
  const wxRect column = Column();
  if (content_.home) return masthead_.Draw(dc, column);
  dc.SetFont(UiFont(20, wxFONTWEIGHT_BOLD));
  dc.SetTextForeground(colours.bright);
  const int top = Px(this, 26);
  const wxString title =
      wxControl::Ellipsize(content_.title, dc, wxELLIPSIZE_END, column.width);
  dc.DrawText(title, column.x, top);
  const wxSize size = dc.GetTextExtent(title);
  if (content_.more.empty()) return;
  dc.SetFont(UiFont(11));
  dc.SetTextForeground(colours.muted);
  const wxSize more = dc.GetTextExtent(content_.more);
  const int left = column.x + size.x + Px(this, 14);
  if (left + more.x > column.GetRight()) return;
  dc.DrawText(content_.more, left, top + (size.y - more.y) * 7 / 10);
}

void BoardPanel::Paint() {
  wxAutoBufferedPaintDC buffer(list_);
  UseScaleOf(buffer, list_);
  buffer.SetBackground(wxBrush(Colours().surface));
  buffer.Clear();
  wxGCDC dc(buffer);
  dc.SetFont(list_->GetFont());
  const int start = list_->GetViewStart().y;
  const int end = list_->GetClientSize().GetHeight();
  for (std::size_t row = 0; row < places_.size(); ++row) {
    wxRect area = places_[row];
    area.Offset(0, -start);
    if (area.GetBottom() < 0 || area.y >= end) continue;
    DrawRow(dc, *dc.GetGraphicsContext(), static_cast<int>(row), area);
  }
  TellRow(list_);
}

namespace {

// Writes one line in the middle of a row, cut where it ends. Returns how wide
// it is.
int Write(wxDC& dc, const wxString& text, int left, int right,
          const wxRect& area, const wxColour& colour) {
  const wxString shown = wxControl::Ellipsize(text, dc, wxELLIPSIZE_END,
                                              std::max(0, right - left));
  dc.SetTextForeground(colour);
  dc.DrawText(shown, left, area.y + (area.height - dc.GetCharHeight()) / 2);
  return dc.GetTextExtent(shown).x;
}

}  // namespace

void BoardPanel::DrawRow(wxDC& dc, wxGraphicsContext& gc, int index,
                         const wxRect& area) {
  const Theme& colours = Colours();
  const TaskRow& row = content_.rows[static_cast<std::size_t>(index)];
  const bool selected = index == selected_;
  const int right = area.GetRight();
  if (row.kind == Kind::kHeading) {
    dc.SetFont(UiFont(11, wxFONTWEIGHT_BOLD));
    const int width = Write(dc, Utf(row.title), area.x, right, area,
                            row.overdue ? colours.overdue : colours.bright);
    dc.SetFont(list_->GetFont());
    Write(dc, Utf(row.when), area.x + width + Px(this, 12), right, area,
          colours.muted);
    return;
  }
  const int left = area.x + Px(this, kTickWidth);
  if (row.kind == Kind::kRemark) {
    Write(dc, Utf(row.title), left, right, area, colours.muted);
    return;
  }
  const bool card = row.kind == Kind::kContinue;
  if (selected || index == hover_ || card) {
    wxRect pill = area;
    pill.Inflate(card ? 0 : Px(this, 8), -Px(this, 1));
    dc.SetBrush(wxBrush(selected ? colours.row : colours.raised));
    dc.SetPen(selected && list_->HasFocus() ? wxPen(colours.accent)
              : card                        ? wxPen(colours.outline)
                                            : *wxTRANSPARENT_PEN);
    dc.DrawRoundedRectangle(pill, Px(this, card ? 10 : 6));
  }
  if (row.kind == Kind::kTask) return DrawTaskRow(dc, gc, index, area);

  const wxColour& muted = selected ? colours.text : colours.muted;
  const int gap = Px(this, 12);
  if (card) {
    const int inside = area.x + Px(this, 14);
    DrawIcon(dc, list_, Icon::kFile,
             {inside, area.y, Px(this, 18), area.height}, colours.muted, 18);
    int at = inside + Px(this, 30);
    const wxString key = Tr("Enter");
    const int end = right - gap - dc.GetTextExtent(key).x;
    Write(dc, key, end, right, area, muted);
    at += Write(dc, Tr("Continue:"), at, end, area, muted) + Px(this, 6);
    dc.SetFont(UiFont(11, wxFONTWEIGHT_BOLD));
    at += Write(dc, Utf(row.title), at, end - gap, area, colours.bright) + gap;
    dc.SetFont(list_->GetFont());
    Write(dc, Utf(row.note), at, end - gap, area, muted);
    return;
  }
  const wxRect mark(area.x, area.y, Px(this, 22), area.height);
  if (row.kind == Kind::kMore) {
    Write(dc, Utf(row.title), left, right, area, colours.link);
    return;
  }
  if (row.kind == Kind::kFind) {
    const wxString key = "Ctrl+P";
    const int end = right - dc.GetTextExtent(key).x;
    Write(dc, key, end, right + 1, area, muted);
    Write(dc, Utf(row.title), left, end - gap, area, colours.link);
    return;
  }
  if (row.kind == Kind::kFold) {
    DrawIcon(dc, list_, row.open ? Icon::kDown : Icon::kRight, mark,
             colours.muted, 16);
    const int width =
        Write(dc, Utf(row.title), left, right, area, colours.bright);
    Write(dc, Utf(row.when), left + width + gap, right, area, muted);
    return;
  }
  DrawIcon(dc, list_, Icon::kFile, mark, colours.muted, 16);
  const wxString when = Utf(row.when);
  const int end = right - dc.GetTextExtent(when).x;
  Write(dc, when, end, right + 1, area, muted);
  const int width =
      Write(dc, Utf(row.title), left, end - gap, area, colours.text);
  Write(dc, Utf(row.note), left + width + gap, end - gap, area, muted);
}

void BoardPanel::DrawTaskRow(wxDC& dc, wxGraphicsContext& gc, int index,
                             const wxRect& area) {
  const Theme& colours = Colours();
  const TaskRow& row = content_.rows[static_cast<std::size_t>(index)];
  const wxColour& muted = index == selected_ ? colours.text : colours.muted;
  const int left = area.x + Px(this, kTickWidth);
  const bool done = row.task.task.done;
  DrawTask(gc, list_, {area.x, area.y, Px(this, 22), area.height}, done);
  const int when_right = WhenRight(area);
  const int gap = Px(this, 16);
  const wxString steps = Utf(row.steps);
  const int steps_width =
      steps.empty() ? 0 : dc.GetTextExtent(steps).x + Px(this, 10);
  const int width = Write(dc, Utf(row.title), left,
                          when_right - when_width_ - gap - steps_width, area,
                          done ? muted : colours.text);
  if (!steps.empty()) {
    Write(dc, steps, left + width + Px(this, 10), when_right - when_width_,
          area, muted);
  }
  if (done) {
    dc.SetPen(wxPen(muted));
    const int middle = area.y + area.height / 2;
    dc.DrawLine(left, middle, left + width, middle);
  }
  const wxString when = Utf(row.when);
  Write(dc, when, when_right - dc.GetTextExtent(when).x, when_right + 1, area,
        row.overdue ? colours.overdue
        : done      ? muted
                    : colours.date);
  if (row.note.empty()) return;
  // One that is written in a note leads there; a list is only a name.
  Write(dc, Utf(row.note), when_right + gap, area.GetRight(), area,
        row.linked ? colours.link : muted);
}

}  // namespace mandua::gui
