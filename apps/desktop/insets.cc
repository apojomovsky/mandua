#include "desktop/insets.h"

#include <wx/control.h>

#include <algorithm>
#include <utility>

#include "desktop/theme.h"

namespace mandua::gui {
namespace {

// Milliseconds after typing, after resizing, and between pictures out of view.
constexpr int kAfterTyping = 300;
constexpr int kAfterResizing = 150;
constexpr int kBetween = 20;
// Views away from which pictures are drawn, as drawing all of them takes long.
constexpr int kNear = 2;

int Rows(int pixels, int row) {
  return (pixels + row - 1) / row;
}

}  // namespace

Insets::Insets(wxStyledTextCtrl& editor, SmoothView& scroller, Draw draw,
               std::function<void()> arrange)
    : editor_(editor),
      scroller_(scroller),
      draw_(std::move(draw)),
      arrange_(std::move(arrange)) {
  timer_.Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
    due_ = true;
    arrange_();
    due_ = false;
  });
}

void Insets::SetLook(int style, const wxFont& font) {
  style_ = style;
  font_ = font;
}

void Insets::Clear() {
  items_.clear();
  placed_.clear();
  timer_.Stop();
  editor_.AnnotationClearAll();
  editor_.ShowLines(0, editor_.GetLineCount() - 1);
}

void Insets::Set(const std::vector<markdown::Inset>& insets) {
  auto before = std::exchange(items_, {});
  const bool same_count = before.size() == insets.size();
  for (std::size_t i = 0; i < insets.size(); ++i) {
    const auto& inset = insets[i];
    Item item;
    const auto alike = [&](const Item& old) {
      return old.inset.kind == inset.kind && old.inset.source == inset.source;
    };
    auto old = before.end();
    if (same_count && before[i].inset.kind == inset.kind) {
      old = before.begin() + static_cast<std::ptrdiff_t>(i);
    }
    if (old == before.end() || !alike(*old)) {
      const auto found = std::find_if(before.begin(), before.end(), alike);
      if (found != before.end()) old = found;
    }
    if (old != before.end()) {
      item = *old;
      if (!alike(*old)) {
        item.settled = false;
        timer_.StartOnce(kAfterTyping);
      }
    }
    item.inset = inset;
    items_.push_back(std::move(item));
  }
}

std::vector<markdown::Inset> Insets::All() const {
  std::vector<markdown::Inset> all;
  for (const auto& item : items_) all.push_back(item.inset);
  return all;
}

const markdown::Inset* Insets::Over(int line) const {
  for (const auto& item : items_) {
    if (item.Rests() && line >= item.first && line <= item.last) {
      return &item.inset;
    }
  }
  return nullptr;
}

bool Insets::Covered(const Item& item) const {
  const auto from = static_cast<std::size_t>(editor_.GetSelectionStart());
  const auto to = static_cast<std::size_t>(editor_.GetSelectionEnd());
  return from != to && from <= item.inset.begin && to >= item.inset.end;
}

void Insets::Extend() {
  const int anchor = editor_.GetAnchor();
  const int caret = editor_.GetCurrentPos();
  int from = std::min(anchor, caret);
  int to = std::max(anchor, caret);
  for (const auto& item : items_) {
    const int begin = static_cast<int>(item.inset.begin);
    const int end = static_cast<int>(item.inset.end);
    // One within a single picture is about its lines.
    const bool outside = from < begin || to > end;
    if (!item.Rests() || !outside || from >= end || to <= begin) continue;
    from = std::min(from, begin);
    to = std::max(to, end);
  }
  if (from == std::min(anchor, caret) && to == std::max(anchor, caret)) return;
  editor_.SetAnchor(anchor <= caret ? from : to);
  editor_.SetCurrentPos(anchor <= caret ? to : from);
}

int Insets::Distance(const Item& item) const {
  const int height = std::max(editor_.GetClientSize().GetHeight(), 1);
  const auto y = [this](std::size_t position) {
    return editor_.PointFromPosition(static_cast<int>(position)).y;
  };
  const int top = y(item.inset.begin);
  const int bottom =
      std::max(y(item.inset.end), top) + item.rows * editor_.TextHeight(0);
  if (top >= height) return top / height;
  return bottom < 0 ? 1 - bottom / height : 0;
}

void Insets::DrawSome(int width) {
  // Shown again, it is painted, which asks for this.
  if (!editor_.IsShownOnScreen() || width <= 0) return;
  bool one = due_;
  bool rest = false;
  for (auto& item : items_) {
    if (item.settled && item.width == width) continue;
    const int distance = Distance(item);
    if (distance > kNear) continue;
    const bool visible = distance == 0;
    const bool now = item.Drawn() ? due_ && (visible || one) : visible || one;
    if (!now) {
      if (item.settled && !timer_.IsRunning()) {
        timer_.StartOnce(kAfterResizing);
      }
      rest = true;
      continue;
    }
    if (!visible) one = false;
    std::string problem;
    const wxBitmap picture = draw_(item.inset, width, problem);
    // The last one still helps while its lines are edited.
    if (picture.IsOk() || !item.open || problem.empty()) item.picture = picture;
    item.problem = std::move(problem);
    item.settled = true;
    item.width = width;
  }
  if (rest && !timer_.IsRunning()) timer_.StartOnce(kBetween);
}

void Insets::Arrange(const Layout& layout) {
  if (arranging_) return;
  arranging_ = true;
  width_ = layout.width;
  for (auto& item : items_) {
    item.first = editor_.LineFromPosition(static_cast<int>(item.inset.begin));
    item.last = editor_.LineFromPosition(static_cast<int>(item.inset.end));
  }
  const bool selected =
      editor_.GetSelectionStart() != editor_.GetSelectionEnd();
  if (selected && layout.extend) Extend();
  const auto from = static_cast<std::size_t>(editor_.GetSelectionStart());
  const auto to = static_cast<std::size_t>(editor_.GetSelectionEnd());
  for (auto& item : items_) {
    const std::size_t begin = item.inset.begin;
    const std::size_t end = item.inset.end;
    const bool inside = selected ? from < end && to > begin && !Covered(item)
                                 : from >= begin && from <= end;
    item.open = inside && (layout.focused || selected || item.open);
  }
  DrawSome(layout.width);
  const int row = std::max(editor_.TextHeight(0), 1);
  for (auto& item : items_) {
    const bool shown = item.Rests() || (item.open && item.picture.IsOk());
    const int picture =
        shown
            ? static_cast<int>(item.picture.GetScaledHeight()) + Px(&editor_, 8)
            : 0;
    item.rows = Rows(picture, row) + (item.problem.empty() ? 0 : 1);
  }
  if (!Placed()) MakeRoom();
  arranging_ = false;
}

bool Insets::Placed() const {
  if (placed_.size() != items_.size()) return false;
  for (std::size_t i = 0; i < items_.size(); ++i) {
    const auto& item = items_[i];
    const bool rests = item.Rests();
    if (placed_[i] !=
        std::vector<int>{item.first, item.last, item.rows, rests ? 1 : 0}) {
      return false;
    }
    // Replacing the lines also takes away what was set for them.
    if (editor_.AnnotationGetLines(rests ? item.first : item.last) !=
            item.rows - (rests ? 1 : 0) ||
        (item.last > item.first &&
         editor_.GetLineVisible(item.last) == rests)) {
      return false;
    }
  }
  return true;
}

void Insets::MakeRoom() {
  const int height = editor_.GetClientSize().GetHeight();
  const int caret = editor_.GetCurrentPos();
  const auto top = [this](int position) {
    return editor_.PointFromPosition(position).y;
  };
  // What stays where it is on the screen.
  int kept = caret;
  const bool hidden = !editor_.GetLineVisible(editor_.LineFromPosition(caret));
  if (hidden || top(caret) < 0 || top(caret) >= height) {
    kept = editor_.PositionFromLine(
        editor_.DocLineFromVisible(editor_.GetFirstVisibleLine()));
  }
  const int before = top(kept);
  editor_.AnnotationClearAll();
  editor_.ShowLines(0, editor_.GetLineCount() - 1);
  placed_.clear();
  for (const auto& item : items_) {
    const bool rests = item.Rests();
    const int rows = item.rows - (rests ? 1 : 0);
    if (rows > 0) {
      const int line = rests ? item.first : item.last;
      editor_.AnnotationSetText(
          line, " " + wxString('\n', static_cast<std::size_t>(rows - 1)));
      editor_.AnnotationSetStyle(line, style_);
    }
    if (rests && item.last > item.first) {
      editor_.HideLines(item.first + 1, item.last);
    }
    placed_.push_back({item.first, item.last, item.rows, rests ? 1 : 0});
  }
  editor_.AnnotationSetVisible(wxSTC_ANNOTATION_STANDARD);
  scroller_.Shift(top(kept) - before);
  if (hidden) {
    editor_.EnsureCaretVisible();
    scroller_.Follow();
  }
  editor_.Refresh();
}

wxRect Insets::Area(const Item& item) const {
  const int row = editor_.TextHeight(0);
  const bool rests = item.Rests();
  const int line = rests ? item.first : item.last;
  const wxPoint start =
      editor_.PointFromPosition(editor_.PositionFromLine(line));
  const int above = rests ? 0 : row * editor_.WrapCount(line);
  return {start.x, start.y + above, width_, item.rows * row};
}

std::size_t Insets::At(const wxPoint& point) const {
  const auto found =
      std::find_if(items_.begin(), items_.end(), [&](const Item& item) {
        return item.rows > 0 && Area(item).Contains(point);
      });
  return static_cast<std::size_t>(found - items_.begin());
}

const markdown::Inset* Insets::Under(const wxPoint& point) const {
  const std::size_t at = At(point);
  return at < items_.size() ? &items_[at].inset : nullptr;
}

wxPoint Insets::Inside(const wxPoint& point) const {
  const Item& item = items_[At(point)];
  return point - Corner(item, Room(item));
}

wxRect Insets::Room(const Item& item) const {
  wxRect room = Area(item);
  if (!item.problem.empty()) room.height -= editor_.TextHeight(0);
  return room;
}

wxPoint Insets::Corner(const Item& item, const wxRect& room) {
  const wxSize size = item.picture.GetScaledSize();
  // As in the formatted note.
  const bool centred = item.inset.kind == markdown::Inset::Kind::kDiagram;
  return {room.x + (centred ? (room.width - size.x) / 2 : 0),
          room.y + (room.height - size.y) / 2};
}

void Insets::Paint(wxDC& dc) {
  const Theme& colours = Colours();
  const int height = editor_.GetClientSize().GetHeight();
  const int row = editor_.TextHeight(0);
  bool waiting = false;
  for (const auto& item : items_) {
    waiting = waiting || (!item.settled && Distance(item) <= kNear);
    if (item.rows == 0) continue;
    const wxRect area = Area(item);
    if (area.y >= height || area.GetBottom() < 0) continue;
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(item.Rests() && Covered(item) ? colours.selection
                                                      : colours.surface));
    dc.DrawRectangle(area);
    const wxRect room = Room(item);
    if (!item.problem.empty()) {
      dc.SetFont(font_);
      dc.SetTextForeground(colours.muted);
      const auto reason = wxControl::Ellipsize(
          wxString::FromUTF8(item.problem.data(), item.problem.size()), dc,
          wxELLIPSIZE_END, area.width);
      dc.DrawText(reason, area.x,
                  room.GetBottom() + 1 + (row - dc.GetCharHeight()) / 2);
    }
    if (!item.picture.IsOk() || room.height <= 0) continue;
    const wxDCClipper clip(dc, room);
    dc.DrawBitmap(item.picture, Corner(item, room), /*useMask=*/true);
    if (!item.problem.empty()) {
      const wxColour& over = colours.surface;
      dc.SetBrush(
          wxBrush(wxColour(over.Red(), over.Green(), over.Blue(), 160)));
      dc.DrawRectangle(room);
    }
  }
  if (waiting && !timer_.IsRunning()) timer_.StartOnce(kBetween);
}

}  // namespace mandua::gui
