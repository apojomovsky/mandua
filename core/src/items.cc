#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "mandua/format.h"
#include "mandua/live_view.h"

#include "line_marks.h"

namespace mandua::markdown {
namespace {

using namespace lines;  // NOLINT(google-build-using-namespace)

constexpr std::size_t kNone = std::string_view::npos;
constexpr std::size_t kTab = 4;
// Text this much further in than it has to be is code.
constexpr std::size_t kCodeAt = 4;

struct Line {
  Range range;
  Marks marks;
  // How far in its text or mark is.
  std::size_t column = 0;
  // The item that it belongs to.
  std::size_t owner = kNone;
  bool blank = false;
  bool code = false;
  bool item = false;
};

struct Item {
  std::size_t line;
  std::size_t parent;
  // Where its mark and its text are, and where they go.
  std::size_t column;
  std::size_t text;
  std::size_t new_column = 0;
  std::size_t new_text = 0;
  int number = 0;
  int new_number = 0;
  // Whether it is numbered after the one before it.
  bool counts = false;
  bool moved = false;
};

std::size_t ColumnAfter(std::string_view text, std::size_t column = 0) {
  for (const char c : text) column += c == '\t' ? kTab - column % kTab : 1;
  return column;
}

// One list, with all that is in it.
class List {
 public:
  // Reads the list around a line that is in one, or nothing.
  List(std::string_view source, const LiveView& view, std::size_t position)
      : source_(source), view_(view) {
    std::vector<Line> above;
    Line line = Read(LineAt(source, position));
    const Line here = line;
    const auto quote = here.marks.quote;
    // Text at the edge is in the list only if it goes on from a line of it.
    std::vector<Line> loose;
    while (line.marks.quote == quote && !Ends(line)) {
      if (Loose(line)) {
        loose.push_back(line);
      } else {
        if (line.blank && !loose.empty()) break;
        above.insert(above.end(), loose.begin(), loose.end());
        loose.clear();
        above.push_back(line);
      }
      if (line.range.begin == 0) break;
      line = Read(LineAt(source, line.range.begin - 1));
    }
    lines_.assign(above.rbegin(), above.rend());
    const auto first =
        std::find_if(lines_.begin(), lines_.end(), [](const Line& each) {
          return each.item;
        });
    lines_.erase(lines_.begin(), first);
    if (lines_.empty() || lines_.back().range.begin != here.range.begin) {
      lines_.clear();
      return;
    }
    for (auto next = source.find('\n', here.range.end); next != kNone;
         next = source.find('\n', lines_.back().range.end)) {
      line = Read(LineAt(source, next + 1));
      if (line.marks.quote != quote || Ends(line)) break;
      if (Loose(line) && lines_.back().blank) break;
      lines_.push_back(line);
    }
    FindItems();
  }

  [[nodiscard]] bool Empty() const { return lines_.empty(); }

  // Where it ends.
  [[nodiscard]] std::size_t End() const { return lines_.back().range.end; }

  // Items chosen by a selection, without those below another one of them.
  [[nodiscard]] std::vector<std::size_t> Chosen(std::size_t begin,
                                                std::size_t end) const {
    std::set<std::size_t> chosen;
    for (const Line& line : lines_) {
      const bool selected =
          begin == end ? begin >= line.range.begin && begin <= line.range.end
                       : line.range.begin < end && line.range.end >= begin;
      if (selected && !line.blank && !line.code && !Loose(line)) {
        chosen.insert(line.owner);
      }
    }
    std::vector<std::size_t> top;
    for (const auto item : chosen) {
      auto above = items_[item].parent;
      while (above != kNone && !chosen.contains(above)) {
        above = items_[above].parent;
      }
      if (above == kNone) top.push_back(item);
    }
    return top;
  }

  void MoveIn(const std::vector<std::size_t>& chosen) {
    // Those beside one that cannot move stay beside it.
    std::set<std::size_t> stay;
    for (const auto item : chosen) {
      const auto parent = items_[item].parent;
      const auto before = Before(item);
      if (before == kNone) stay.insert(parent);
      if (stay.contains(parent)) continue;
      items_[item].parent = before;
      items_[item].moved = true;
    }
  }

  void MoveOut(const std::vector<std::size_t>& chosen) {
    for (const auto item : chosen) {
      const auto parent = items_[item].parent;
      if (parent == kNone) continue;
      items_[item].parent = items_[parent].parent;
      items_[item].moved = true;
      // Those after it stay where they are, which is below it now.
      for (auto next = item + 1; next < items_.size(); ++next) {
        if (items_[next].parent == parent) items_[next].parent = item;
      }
    }
  }

  void Write(Changes& changes) {
    Place();
    const bool tabs =
        std::any_of(lines_.begin(), lines_.end(), [this](const Line& line) {
          return Lead(line).find('\t') != kNone;
        });
    for (const Line& line : lines_) {
      // Text at the edge looks apart from the list, and stays.
      if (line.blank || Loose(line)) continue;
      const Item& item = items_[line.owner];
      const auto start = line.range.begin + line.marks.quote;
      if (line.item) {
        Indent(changes, start, item.column, item.new_column, tabs);
        if (item.number != item.new_number) {
          const auto at = line.range.begin + line.marks.begin;
          changes.Add(at, source_.find_first_not_of("0123456789", at),
                      std::to_string(item.new_number));
        }
      } else if (line.column >= item.text) {
        // What is further in than the text of the item stays so.
        Indent(changes, start, item.text, item.new_text, tabs);
      } else {
        const auto further = line.column + item.new_column;
        Indent(changes, start, line.column,
               further > item.column ? further - item.column : 0, tabs);
      }
    }
  }

 private:
  Line Read(Range range) const {
    Line line{range,
              ReadMarks(source_.substr(range.begin, range.end - range.begin))};
    const auto at = range.begin + line.marks.begin;
    line.blank = at >= range.end;
    line.column = ColumnAfter(Lead(line));
    line.code = !line.blank && view_.bytes[at].look == Look::kCodeBlock;
    line.item = !line.code && (line.marks.mark == Mark::kBullet ||
                               line.marks.mark == Mark::kNumber);
    return line;
  }

  // The blanks before its text or mark.
  [[nodiscard]] std::string_view Lead(const Line& line) const {
    return source_.substr(line.range.begin + line.marks.quote,
                          line.marks.begin - line.marks.quote);
  }

  static bool Loose(const Line& line) {
    return !line.blank && !line.item && line.column == 0;
  }

  static bool Ends(const Line& line) {
    return line.column == 0 && (line.code || line.marks.mark == Mark::kHeading);
  }

  void FindItems() {
    std::vector<std::size_t> open;
    for (std::size_t i = 0; i < lines_.size(); ++i) {
      Line& line = lines_[i];
      if (line.item) {
        while (!open.empty() && line.column < items_[open.back()].text) {
          open.pop_back();
        }
        const auto& marks = line.marks;
        const auto text = source_.substr(line.range.begin + marks.begin,
                                         marks.box - marks.begin);
        const auto mark = std::min(text.find_first_of(" \t"), text.size());
        auto place = ColumnAfter(text, line.column);
        // Blanks beyond those are part of the text.
        const auto least = line.column + mark + 1;
        if (line.range.begin + marks.box >= line.range.end ||
            place > least + kCodeAt - 1) {
          place = least;
        }
        const int number = marks.mark == Mark::kNumber ? marks.value : -1;
        items_.push_back({i, open.empty() ? kNone : open.back(), line.column,
                          place, 0, 0, number, number});
        items_.back().counts =
            number >= 0 && NumberBefore(items_.size() - 1) == number - 1;
        open.push_back(items_.size() - 1);
      }
      line.owner = items_.size() - 1;
      if (line.item || line.blank) continue;
      // Text goes with the deepest item that it is under.
      for (auto at = open.size(); at-- > 0;) {
        if (line.column >= items_[open[at]].text) {
          line.owner = open[at];
          break;
        }
      }
    }
  }

  // The item before another one in the same level.
  [[nodiscard]] std::size_t Before(std::size_t item) const {
    for (auto at = item; at-- > 0;) {
      if (items_[at].parent == items_[item].parent) return at;
    }
    return kNone;
  }

  // The last number in the same level, or -1.
  [[nodiscard]] int NumberBefore(std::size_t item) const {
    for (auto at = Before(item); at != kNone; at = Before(at)) {
      if (items_[at].number >= 0) return items_[at].new_number;
    }
    return -1;
  }

  // Works out numbers and columns, from the first item on.
  void Place() {
    const bool tabs =
        std::any_of(items_.begin(), items_.end(), [this](const Item& item) {
          return Lead(lines_[item.line]).find('\t') != kNone;
        });
    for (std::size_t i = 0; i < items_.size(); ++i) {
      Item& item = items_[i];
      const auto before = Before(i);
      if (item.number >= 0) {
        const int last = NumberBefore(i);
        if (last < 0 && (item.moved || item.counts)) item.new_number = 1;
        if (last >= 0 && (item.moved || item.counts)) {
          item.new_number = last + 1;
        }
      }
      const auto* parent =
          item.parent == kNone ? nullptr : &items_[item.parent];
      const auto least = parent == nullptr ? 0 : parent->new_text;
      if (!item.moved && Kept(item, parent)) {
        const auto shift = parent == nullptr ? 0 : parent->column;
        const auto by = parent == nullptr ? 0 : parent->new_column;
        item.new_column = item.column - shift + by;
      } else if (before != kNone) {
        item.new_column = items_[before].new_column;
      } else {
        item.new_column = least;
        if (tabs) item.new_column = (least + kTab - 1) / kTab * kTab;
      }
      item.new_column = std::clamp(item.new_column, least, least + kCodeAt - 1);
      const auto digits = [](int number) {
        return number < 0 ? 0 : std::to_string(number).size();
      };
      item.new_text = item.new_column + (item.text - item.column) +
                      digits(item.new_number) - Digits(item);
    }
  }

  // The digits as written, as there may be zeros before.
  [[nodiscard]] std::size_t Digits(const Item& item) const {
    if (item.number < 0) return 0;
    if (item.number == item.new_number) {
      return std::to_string(item.number).size();
    }
    const Line& line = lines_[item.line];
    const auto at = line.range.begin + line.marks.begin;
    return source_.find_first_not_of("0123456789", at) - at;
  }

  // Whether it can keep its distance to the item that it is below.
  static bool Kept(const Item& item, const Item* parent) {
    return parent == nullptr || item.column >= parent->text;
  }

  // Changes the blanks up to a column, and keeps those after it.
  void Indent(Changes& changes, std::size_t start, std::size_t from,
              std::size_t to, bool tabs) const {
    if (from == to) return;
    auto end = start;
    std::size_t column = 0;
    while (column < from) {
      column = ColumnAfter(source_.substr(end, 1), column);
      ++end;
    }
    std::string blanks;
    if (tabs) blanks.assign(to / kTab, '\t');
    blanks.append(tabs ? to % kTab : to, ' ');
    // A tab may have gone further.
    blanks.append(column - from, ' ');
    changes.Add(start, end, blanks);
  }

  std::string_view source_;
  const LiveView& view_;
  std::vector<Line> lines_;
  std::vector<Item> items_;
};

// Calls visit(list, items) for each list with something selected.
template <typename Visit>
void ForLists(std::string_view source, std::size_t begin, std::size_t end,
              Visit visit) {
  const LiveView view = ViewLive(source);
  for (auto at = begin;;) {
    List list(source, view, at);
    auto last = LineAt(source, at).end;
    if (!list.Empty()) {
      last = list.End();
      if (const auto chosen = list.Chosen(begin, end); !chosen.empty()) {
        visit(list, chosen);
      }
    }
    const auto next = source.find('\n', last);
    if (next == kNone || next + 1 >= end) return;
    at = next + 1;
  }
}

}  // namespace

std::optional<TextEdit> MoveItems(std::string_view source, std::size_t begin,
                                  std::size_t end, bool in) {
  Changes changes(source);
  ForLists(source, begin, end, [&](List& list, const auto& chosen) {
    if (in) {
      list.MoveIn(chosen);
    } else {
      list.MoveOut(chosen);
    }
    list.Write(changes);
  });
  return changes.Edit(changes.Map(begin, /*after=*/begin == end),
                      changes.Map(end, /*after=*/true));
}

bool HasItems(std::string_view source, std::size_t begin, std::size_t end) {
  bool any = false;
  ForLists(source, begin, end, [&any](const List&, const auto&) {
    any = true;
  });
  return any;
}

std::optional<TextEdit> EraseMark(std::string_view source, std::size_t cursor) {
  const Range line = LineAt(source, cursor);
  const Marks marks =
      ReadMarks(source.substr(line.begin, line.end - line.begin));
  if ((marks.mark != Mark::kBullet && marks.mark != Mark::kNumber) ||
      (cursor != line.begin + marks.text && cursor != line.begin)) {
    return std::nullopt;
  }
  const LiveView view = ViewLive(source);
  if (view.bytes[line.begin + marks.begin].look == Look::kCodeBlock) {
    return std::nullopt;
  }
  // Below another item it is still text of that one.
  const bool nested = marks.begin >= marks.quote + 2;
  const auto from = line.begin + (nested ? marks.begin : marks.quote);
  return TextEdit{from, line.begin + marks.text, "", from, from};
}

}  // namespace mandua::markdown
