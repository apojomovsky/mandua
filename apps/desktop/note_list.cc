#include "desktop/note_list.h"

#include <wx/control.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "mandua/note_names.h"

#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/theme.h"

namespace mandua::gui {

namespace {

// How often a drag scrolls, and for how many times it stays over a folder
// before that unfolds.
constexpr int kDragPause = 40;
constexpr int kDragWait = 15;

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

// What a row shows, for who hears it.
wxString Spoken(const ListItem& item) {
  wxString all = item.label;
  const auto add = [&all](const wxString& more) {
    if (!more.empty()) all += ", " + more;
  };
  if (item.kind == ListItem::Kind::kFolder) {
    add(item.expanded ? Tr("Expanded") : Tr("Collapsed"));
  }
  add(item.detail);
  add(item.line);
  return all;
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
  NameRows(this, {[this] {
                    return static_cast<int>(items_.size());
                  },
                  [this] {
                    return Selected() ? selected_ : -1;
                  },
                  [this](int row) {
                    return Spoken(items_[static_cast<std::size_t>(row)]);
                  },
                  // Those of a pop-up are moved from the field over them.
                  background == &Theme::popup});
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
  drag_clock_.SetOwner(this);
  Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
    DragOn();
  });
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
    if (!chosen_.contains(item.key)) Forget();
    handlers_.menu(&item);
  });
  Bind(wxEVT_CONTEXT_MENU, [this](wxContextMenuEvent& event) {
    // That of the mouse was already seen to.
    if (!handlers_.menu || event.GetPosition() != wxDefaultPosition) return;
    if (Selected()) Reveal(selected_);
    const int below =
        Selected() ? (selected_ + 1) * RowHeight() - GetViewStart().y : 0;
    menu_place_ = ClientToScreen(wxPoint(Px(this, 24), below));
    if (Selected() && !IsRemark(*Current())) {
      const ListItem item = *Current();
      if (!chosen_.contains(item.key)) Forget();
      handlers_.menu(&item);
    } else {
      handlers_.menu(nullptr);
    }
    menu_place_ = wxDefaultPosition;
  });
}

void NoteList::Press(const wxMouseEvent& event) {
  SetFocus();
  const int row = RowAt(event);
  if (row < 0) return Forget();
  before_ = Selected() && Current()->kind == ListItem::Kind::kNote
                ? Current()->key
                : wxString();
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
      if (!drag_clock_.IsRunning()) drag_clock_.Start(kDragPause);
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
  drag_clock_.Stop();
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
    return;
  }
  if (several_ && item.kind == ListItem::Kind::kNote &&
      (event.ControlDown() || event.ShiftDown())) {
    return Choose(item.key, event.ShiftDown());
  }
  Forget();
  // A place in a note is chosen with the click, and not only shown.
  if (handlers_.select && item.kind == ListItem::Kind::kNote && !item.at) {
    handlers_.select(item);
  } else if (handlers_.activate) {
    handlers_.activate(item);
  }
}

void NoteList::Interrupt() {
  drag_clock_.Stop();
  pressed_.reset();
  if (std::exchange(dragging_, false) && handlers_.cancel) handlers_.cancel();
}

// Reaches what is out of sight: the edges scroll, and folded folders open.
void NoteList::DragOn() {
  if (!dragging_) return drag_clock_.Stop();
  const wxPoint at = ScreenToClient(wxGetMousePosition());
  const wxRect area = GetClientRect();
  if (!area.Contains(at)) {
    over_ = -1;
    return;
  }
  const int edge = RowHeight();
  const int step = at.y < edge                  ? -edge / 3
                   : at.y >= area.height - edge ? edge / 3
                                                : 0;
  if (step != 0) {
    const int before = GetViewStart().y;
    Scroll(0, std::max(0, before + step));
    if (GetViewStart().y != before) {
      over_ = -1;
      handlers_.drag(*pressed_, ClientToScreen(at));
      return;
    }
  }
  const int row = RowAt(at.y);
  if (row != std::exchange(over_, row)) over_ticks_ = 0;
  if (row < 0 || ++over_ticks_ != kDragWait || !handlers_.unfold) return;
  const ListItem item = items_[static_cast<std::size_t>(row)];
  if (item.kind == ListItem::Kind::kFolder && !item.expanded) {
    handlers_.unfold(item);
  }
}

// Adds a note to those chosen together or takes it out, or takes all up to it.
void NoteList::Choose(const wxString& key, bool through) {
  if (chosen_.empty() && !before_.empty()) {
    chosen_.insert(before_);
    anchor_ = before_;
  }
  if (through && !anchor_.empty()) {
    chosen_.clear();
    bool within = false;
    for (std::size_t i = 0; i < items_.size(); ++i) {
      const ListItem& item = items_[i];
      if (item.kind != ListItem::Kind::kNote || Continues(i)) continue;
      const bool end = item.key == key || item.key == anchor_;
      if (within || end) chosen_.insert(item.key);
      if (end && key != anchor_) within = !within;
    }
  } else {
    if (chosen_.erase(key) == 0) chosen_.insert(key);
    anchor_ = key;
  }
  Refresh();
}

void NoteList::Forget() {
  if (chosen_.empty()) return;
  chosen_.clear();
  Refresh();
}

std::vector<wxString> NoteList::Chosen() const {
  std::vector<wxString> keys;
  for (std::size_t i = 0; i < items_.size(); ++i) {
    const ListItem& item = items_[i];
    if (item.kind == ListItem::Kind::kNote && !Continues(i) &&
        chosen_.contains(item.key)) {
      keys.push_back(item.key);
    }
  }
  if (keys.size() < 2) keys.clear();
  return keys;
}

std::optional<ListItem> NoteList::Neighbour(
    const std::vector<wxString>& gone) const {
  const auto stays = [&gone](const ListItem& item) {
    return item.kind == ListItem::Kind::kFolder ||
           (item.kind == ListItem::Kind::kNote && !item.key.empty() &&
            std::find(gone.begin(), gone.end(), item.key) == gone.end());
  };
  const auto from = static_cast<std::size_t>(std::max(selected_, 0));
  for (std::size_t i = from; i < items_.size(); ++i) {
    if (stays(items_[i])) return items_[i];
  }
  for (std::size_t i = std::min(from, items_.size()); i > 0; --i) {
    if (stays(items_[i - 1])) return items_[i - 1];
  }
  return std::nullopt;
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
  const int at = Top();
  // Which of the rows of its note is selected.
  int within = 0;
  while (Selected() && Continues(static_cast<std::size_t>(selected_))) {
    --selected_;
    ++within;
  }
  SetItems(std::move(items), selected);
  if (Selected() && Current()->key != before) return;
  while (Selected() && within > 0 && selected_ + 1 < std::ssize(items_) &&
         Continues(static_cast<std::size_t>(selected_) + 1)) {
    ++selected_;
    --within;
  }
  ScrollTo(at);
}

const ListItem* NoteList::First() const {
  const auto found =
      std::find_if(items_.begin(), items_.end(), [](const ListItem& item) {
        return item.kind != ListItem::Kind::kHeading;
      });
  return found == items_.end() ? nullptr : &*found;
}

void NoteList::ScrollTo(int top) {
  glide_.Stop();
  Scroll(0, top);
}

bool NoteList::Continues(std::size_t row) const {
  const auto note = ListItem::Kind::kNote;
  return row > 0 && items_[row].kind == note && items_[row - 1].kind == note &&
         items_[row].key == items_[row - 1].key;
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
  // It may be a line of that note.
  if (Selected() && Current()->kind == kind && Current()->key == key) {
    Reveal(selected_);
    Refresh();
    return true;
  }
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
  // There may be nothing but a heading.
  if (!Selected()) return;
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
  const int code = event.GetKeyCode();
  if (several_ && event.ShiftDown() && (code == WXK_UP || code == WXK_DOWN)) {
    // Past folders, which are not chosen together with notes.
    int row = selected_;
    const int step = code == WXK_UP ? -1 : 1;
    do {
      row += step;
      if (row < 0 || row >= static_cast<int>(items_.size())) return;
    } while (items_[static_cast<std::size_t>(row)].kind !=
             ListItem::Kind::kNote);
    before_ = Selected() && Current()->kind == ListItem::Kind::kNote
                  ? Current()->key
                  : wxString();
    selected_ = row;
    Reveal(row);
    return Choose(items_[static_cast<std::size_t>(row)].key, /*through=*/true);
  }
  if (code == WXK_ESCAPE && !chosen_.empty()) return Forget();
  if (code == WXK_UP || code == WXK_DOWN || code == WXK_HOME ||
      code == WXK_END || code == WXK_PAGEUP || code == WXK_PAGEDOWN) {
    Forget();
  }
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
  TellRow(this);
}

void NoteList::DrawRow(wxDC& dc, std::size_t row, const wxRect& area) const {
  const ListItem& item = items_[row];
  const bool selected =
      static_cast<int>(row) == selected_ ||
      (item.kind == ListItem::Kind::kNote && chosen_.contains(item.key));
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
  if (item.kind == ListItem::Kind::kCreate ||
      item.kind == ListItem::Kind::kMore) {
    colour = Colours().accent;
  }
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
  const auto where = item.depth > 0 && (item.at || !InSidebar())
                         ? wxELLIPSIZE_END
                         : wxELLIPSIZE_MIDDLE;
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
