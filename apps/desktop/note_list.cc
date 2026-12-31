#include "desktop/note_list.h"

#include <wx/control.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "mandua/note_names.h"

#include "desktop/language.h"
#include "desktop/theme.h"

namespace mandua::gui {

namespace {

// Draws a text cut to a width, with some of it in the accent colour. Returns
// the width drawn.
int DrawMarked(wxDC& dc, const wxString& text, std::vector<Span> marks,
               wxPoint at, int width, const wxColour& colour,
               wxEllipsizeMode where) {
  const wxString shown =
      wxControl::Ellipsize(text, dc, where, std::max(width, 0));
  dc.SetTextForeground(colour);
  const int whole = dc.GetTextExtent(shown).GetWidth();
  const std::size_t end = shown.size();
  if (shown != text && !shown.empty()) {
    // Some dots stand for what was cut, before the end that both have.
    std::size_t begin = 0;
    while (begin < end && shown[begin] == text[begin]) ++begin;
    std::size_t tail = 0;
    while (tail < end - begin &&
           shown[end - 1 - tail] == text[text.size() - 1 - tail]) {
      ++tail;
    }
    marks = CutMarks(marks, {begin, text.size() - tail}, end - begin - tail);
  }
  if (shown.empty() || marks.empty()) {
    dc.DrawText(shown, at);
    return whole;
  }
  wxArrayInt places;
  dc.GetPartialTextExtents(shown, places);
  const auto draw = [&](std::size_t from, std::size_t to, const wxColour& its) {
    if (from >= to) return;
    dc.SetTextForeground(its);
    dc.DrawText(shown.Mid(from, to - from),
                at.x + (from == 0 ? 0 : places[from - 1]), at.y);
  };
  std::size_t done = 0;
  for (const auto& mark : marks) {
    draw(done, std::min(mark.begin, end), colour);
    draw(std::min(mark.begin, end), std::min(mark.end, end), Colours().accent);
    done = std::min(mark.end, end);
  }
  draw(done, shown.size(), colour);
  return whole;
}

}  // namespace

bool NoteList::IsRemark(const ListItem& item) {
  return item.key.empty() && item.kind == ListItem::Kind::kNote;
}

NoteList::NoteList(wxWindow* parent, wxColour Theme::* background)
    : wxScrolledCanvas(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                       wxBORDER_NONE | wxWANTS_CHARS),
      background_(background),
      glide_(this, ScrolledTarget(this, [this] {
               // Another row came under the pointer.
               const auto pointer = ScreenToClient(wxGetMousePosition());
               hover_ =
                   GetClientRect().Contains(pointer) ? RowAt(pointer.y) : -1;
               Refresh();
             })) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Restyle();
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    Paint();
  });
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    Refresh();
    event.Skip();
  });
  Bind(wxEVT_KEY_DOWN, &NoteList::HandleKey, this);
  for (const auto& type : {wxEVT_SET_FOCUS, wxEVT_KILL_FOCUS}) {
    Bind(type, [this](wxFocusEvent& event) {
      event.Skip();
      Refresh();
    });
  }
  Bind(wxEVT_MOTION, [this](wxMouseEvent& event) {
    Point(event);
  });
  Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) {
    hover_ = -1;
    Refresh();
  });
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
    Press(event);
  });
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
    Release(event);
  });
  Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent&) {
    Interrupt();
  });
  Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent& event) {
    const int row = RowAt(event);
    if (row < 0) return;
    selected_ = row;
    Refresh();
    Activate();
  });
  Bind(wxEVT_RIGHT_DOWN, [this](wxMouseEvent& event) {
    if (!handlers_.menu) return;
    SetFocus();
    const int row = RowAt(event);
    if (row < 0) return handlers_.menu(nullptr);
    selected_ = row;
    Refresh();
    const ListItem item = items_[static_cast<std::size_t>(row)];
    handlers_.menu(&item);
  });
}

void NoteList::Press(const wxMouseEvent& event) {
  SetFocus();
  const int row = RowAt(event);
  if (row < 0) return;
  selected_ = row;
  pressed_ = items_[static_cast<std::size_t>(row)];
  pressed_at_ = event.GetPosition();
  if (!HasCapture()) CaptureMouse();
  Refresh();
}

void NoteList::Point(const wxMouseEvent& event) {
  if (pressed_ && handlers_.drag) {
    const wxPoint moved = event.GetPosition() - pressed_at_;
    const int threshold = Px(this, 5);
    dragging_ = dragging_ || std::abs(moved.x) > threshold ||
                std::abs(moved.y) > threshold;
    if (dragging_) {
      handlers_.drag(*pressed_, ClientToScreen(event.GetPosition()));
      return;
    }
  }
  const int row = RowAt(event);
  if (row != hover_) {
    hover_ = row;
    const auto over = static_cast<std::size_t>(row);
    const bool cut = row >= 0 && cut_.contains(over);
    SetToolTip(cut ? items_[over].key : wxString());
    Refresh();
  }
}

void NoteList::Release(const wxMouseEvent& event) {
  if (HasCapture()) ReleaseMouse();
  if (!pressed_) return;
  // The handlers may replace the rows.
  const ListItem item = *std::exchange(pressed_, std::nullopt);
  if (std::exchange(dragging_, false)) {
    if (handlers_.drop) {
      handlers_.drop(item, ClientToScreen(event.GetPosition()));
    }
    return;
  }
  // As for a button, releasing elsewhere is not a click.
  if (!GetClientRect().Contains(event.GetPosition())) return;
  if (handlers_.pick && (event.ControlDown() || event.ShiftDown())) {
    handlers_.pick(item, event.ShiftDown());
  } else if (handlers_.select && item.kind == ListItem::Kind::kNote) {
    handlers_.select(item);
  } else if (handlers_.activate) {
    handlers_.activate(item);
  }
}

void NoteList::Interrupt() {
  pressed_.reset();
  if (std::exchange(dragging_, false) && handlers_.cancel) handlers_.cancel();
}

void NoteList::Restyle() {
  SetFont(UiFont(10.5));
  Measure();
  Refresh();
}

const ListItem* NoteList::Current() const {
  return Selected() ? &items_[static_cast<std::size_t>(selected_)] : nullptr;
}

void NoteList::SetHandlers(Handlers handlers) {
  handlers_ = std::move(handlers);
}

void NoteList::SetItems(std::vector<ListItem> items, const wxString& selected) {
  items_ = std::move(items);
  selected_ = -1;
  hover_ = -1;
  cut_.clear();
  Measure();
  if (!Select(selected)) Refresh();
}

void NoteList::Replace(std::vector<ListItem> items, const wxString& selected) {
  const wxString before = Selected() ? Current()->key : wxString();
  const int at = GetViewStart().y;
  SetItems(std::move(items), selected);
  if (Selected() && Current()->key != before) return;
  glide_.Stop();
  Scroll(0, at);
}

bool NoteList::InSight() const {
  if (!Selected()) return false;
  const int top = selected_ * RowHeight() - GetViewStart().y;
  return top >= 0 && top + RowHeight() <= GetClientSize().GetHeight();
}

void NoteList::RevealSelected() {
  if (Selected()) Reveal(selected_);
}

bool NoteList::Select(const wxString& key, ListItem::Kind kind) {
  if (key.empty()) return false;
  for (std::size_t i = 0; i < items_.size(); ++i) {
    if (IsHeading(static_cast<int>(i))) continue;
    const bool folder = items_[i].kind == ListItem::Kind::kFolder;
    if (folder != (kind == ListItem::Kind::kFolder) || items_[i].key != key) {
      continue;
    }
    selected_ = static_cast<int>(i);
    Reveal(selected_);
    Refresh();
    return true;
  }
  return false;
}

void NoteList::Deselect() {
  selected_ = -1;
  Refresh();
}

std::optional<wxString> NoteList::FolderAt(const wxPoint& point) const {
  const wxPoint inside = ScreenToClient(point);
  if (!GetClientRect().Contains(inside)) return std::nullopt;
  const int row = RowAt(inside.y);
  if (row < 0) return wxString();
  const ListItem& item = items_[static_cast<std::size_t>(row)];
  if (item.kind == ListItem::Kind::kFolder) return item.key;
  return item.key.Contains("/") ? item.key.BeforeLast('/') : wxString();
}

void NoteList::Mark(std::optional<wxString> folder) {
  if (marked_ == folder) return;
  marked_ = std::move(folder);
  Refresh();
}

bool NoteList::Marked(const ListItem& item) const {
  return marked_ &&
         (item.key.StartsWith(*marked_ + "/") ||
          (item.kind == ListItem::Kind::kFolder && item.key == *marked_));
}

void NoteList::Move(int delta) {
  if (items_.empty()) return;
  const int last = static_cast<int>(items_.size()) - 1;
  const int from = selected_;
  selected_ = std::clamp(selected_ + delta, 0, last);
  // A heading is passed by, except at the beginning.
  if (IsHeading(selected_)) {
    const int next = selected_ + (delta < 0 && selected_ > 0 ? -1 : 1);
    selected_ = next <= last ? next : from;
    Reveal(selected_ > 0 && IsHeading(selected_ - 1) ? selected_ - 1
                                                     : selected_);
  }
  const auto row = static_cast<std::size_t>(selected_);
  Reveal(selected_);
  Refresh();
  if (handlers_.select) handlers_.select(items_[row]);
}

void NoteList::Step(int delta) {
  const int count = static_cast<int>(items_.size());
  int row = selected_;
  for (int i = 0; i < count; ++i) {
    row = row < 0 ? (delta > 0 ? 0 : count - 1) : (row + delta + count) % count;
    if (IsHeading(row)) continue;
    selected_ = row;
    // With the heading over it, which has no other way to show.
    if (row > 0 && IsHeading(row - 1)) Reveal(row - 1);
    Reveal(row);
    return Refresh();
  }
}

bool NoteList::IsHeading(int row) const {
  return items_[static_cast<std::size_t>(row)].kind == ListItem::Kind::kHeading;
}

void NoteList::Activate() {
  if (!Selected() || !handlers_.activate) return;
  // The handler may replace the rows.
  const ListItem item = items_[static_cast<std::size_t>(selected_)];
  handlers_.activate(item);
}

int NoteList::RowHeight() const {
  return Px(this, 28);
}

void NoteList::Measure() {
  SetScrollRate(0, 1);
  SetVirtualSize(1, static_cast<int>(items_.size()) * RowHeight());
}

void NoteList::Reveal(int row) {
  glide_.Stop();
  const int top = row * RowHeight();
  const int hidden_below = top + RowHeight() - GetClientSize().GetHeight();
  const int now = GetViewStart().y;
  if (top < now) {
    Scroll(0, top);
  } else if (hidden_below > now) {
    Scroll(0, hidden_below);
  }
}

bool NoteList::Selected() const {
  return selected_ >= 0 && selected_ < static_cast<int>(items_.size());
}

int NoteList::RowAt(int y) const {
  const int row = (GetViewStart().y + y) / RowHeight();
  const bool any = y >= 0 && row < static_cast<int>(items_.size());
  if (!any || IsHeading(row)) return -1;
  // A note without a key only says that there is none.
  return IsRemark(items_[static_cast<std::size_t>(row)]) ? -1 : row;
}

void NoteList::HandleKey(wxKeyEvent& event) {
  switch (event.GetKeyCode()) {
    case WXK_UP:
      Move(-1);
      break;
    case WXK_DOWN:
      Move(1);
      break;
    case WXK_HOME:
      Move(-static_cast<int>(items_.size()));
      break;
    case WXK_END:
      Move(static_cast<int>(items_.size()));
      break;
    case WXK_PAGEUP:
    case WXK_PAGEDOWN: {
      const int page = std::max(1, GetClientSize().y / RowHeight() - 1);
      Move(event.GetKeyCode() == WXK_PAGEUP ? -page : page);
      break;
    }
    case WXK_LEFT:
    case WXK_RIGHT:
      Turn(event.GetKeyCode() == WXK_RIGHT);
      break;
    case WXK_RETURN:
      Activate();
      break;
    case WXK_DELETE:
      if (Selected() && handlers_.remove) {
        handlers_.remove(items_[static_cast<std::size_t>(selected_)]);
      }
      break;
    default:
      if (!handlers_.key || !handlers_.key(event)) event.Skip();
  }
}

// Right opens a folder or enters it; Left closes it or goes to the one around.
void NoteList::Turn(bool right) {
  if (!Selected()) return;
  const ListItem& item = items_[static_cast<std::size_t>(selected_)];
  const bool folder = item.kind == ListItem::Kind::kFolder;
  if (folder && item.expanded != right) return Activate();
  if (right) {
    if (folder) Move(1);
    return;
  }
  for (int row = selected_ - 1; row >= 0; --row) {
    if (items_[static_cast<std::size_t>(row)].depth < item.depth) {
      return Move(row - selected_);
    }
  }
}

void NoteList::Paint() {
  wxAutoBufferedPaintDC buffer(this);
  UseScaleOf(buffer, this);
  const bool all = marked_ && marked_->empty();
  buffer.SetBackground(
      wxBrush(all ? Colours().selection : Colours().*background_));
  buffer.Clear();
  wxGCDC dc(buffer);
  dc.SetFont(GetFont());
  const int height = RowHeight();
  const wxSize area = GetClientSize();
  const int start = GetViewStart().y;
  for (int row = start / height; row < static_cast<int>(items_.size()); ++row) {
    const int top = row * height - start;
    if (top >= area.GetHeight()) break;
    DrawRow(dc, static_cast<std::size_t>(row),
            wxRect(0, top, area.GetWidth(), height));
  }
}

void NoteList::DrawRow(wxDC& dc, std::size_t row, const wxRect& area) const {
  const ListItem& item = items_[row];
  const bool selected = static_cast<int>(row) == selected_;
  if (Marked(item)) {
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(Colours().selection));
    dc.DrawRectangle(area);
  }
  cut_.erase(row);
  wxRect pill = area;
  pill.Deflate(Px(this, 8), Px(this, 1));
  if (selected || static_cast<int>(row) == hover_) {
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(selected ? Colours().row : Colours().raised));
    // Which list has the keyboard is told by a line around the row.
    if (selected && HasFocus()) dc.SetPen(wxPen(Colours().accent));
    dc.DrawRoundedRectangle(pill, Px(this, 6));
  }
  const int text_top = area.y + (area.height - dc.GetCharHeight()) / 2;
  const int step = Px(this, 16);
  int left = pill.x + Px(this, 8);
  // A line from each open folder down to its last note.
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(wxBrush(Colours().outline));
  for (int i = 0; i < item.depth; ++i, left += step) {
    dc.DrawRectangle(left + step / 2, area.y, 1, area.height);
  }
  const wxRect mark(left, area.y, step, area.height);
  if (item.kind == ListItem::Kind::kFolder) {
    DrawIcon(dc, this, item.expanded ? Icon::kFolderOpen : Icon::kFolder, mark,
             selected ? Colours().bright : Colours().muted, 15);
  } else if (item.icon) {
    DrawIcon(dc, this, *item.icon, mark,
             selected ? Colours().bright : Colours().muted, 15);
  }
  left += Px(this, 20);

  const int right = pill.GetRight() - Px(this, 10);
  int detail_width = 0;
  const bool fits =
      !item.yields ||
      dc.GetTextExtent(item.label + item.detail).GetWidth() + Px(this, 16) <=
          right - left;
  if (!item.detail.empty() && fits) {
    const wxString detail = wxControl::Ellipsize(
        item.detail, dc, wxELLIPSIZE_START, pill.width / 2);
    detail_width = dc.GetTextExtent(detail).GetWidth() + Px(this, 8);
    dc.SetTextForeground(item.warns ? Colours().warning
                         : selected ? Colours().text
                                    : Colours().muted);
    dc.DrawText(detail, right - detail_width + Px(this, 8), text_top);
    if (detail != item.detail) cut_.insert(row);
  }
  const wxColour muted = selected ? Colours().text : Colours().muted;
  wxColour colour = selected ? Colours().bright : Colours().text;
  if (IsRemark(item)) colour = muted;
  if (item.kind == ListItem::Kind::kCreate) colour = Colours().accent;
  if (item.kind == ListItem::Kind::kHeading) {
    colour = Colours().muted;
    dc.SetPen(wxPen(Colours().border));
    if (InSidebar()) {
      // Over the drawings of the rows, whose names begin after them.
      left = pill.x + Px(this, 8);
    } else {
      dc.DrawLine(pill.x, area.y, pill.GetRight(), area.y);
    }
  }
  const int room = right - left - detail_width;
  // The end of a name often tells it from others; that of a line does not.
  const auto where =
      item.depth > 0 && !InSidebar() ? wxELLIPSIZE_END : wxELLIPSIZE_MIDDLE;
  const int whole = dc.GetTextExtent(item.label).GetWidth();
  if (whole > (item.line.empty() ? room : room / 2)) cut_.insert(row);
  if (item.line.empty()) {
    DrawMarked(dc, item.label, item.marks, {left, text_top}, room, colour,
               where);
    return;
  }
  // A long name leaves half of the row to the line.
  const int name = DrawMarked(dc, item.label, item.marks, {left, text_top},
                              room / 2, colour, where) +
                   Px(this, 12);
  DrawMarked(dc, item.line, item.line_marks, {left + name, text_top},
             room - name, muted, wxELLIPSIZE_END);
}

}  // namespace mandua::gui
