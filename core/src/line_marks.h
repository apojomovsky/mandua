#pragma once

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mandua/format.h"

// What the editing of lines by their marks shares.
namespace mandua::markdown::lines {

// Longest number a list item may have.
inline constexpr std::size_t kMaxDigits = 9;

inline bool Blank(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

inline bool AllBlank(std::string_view text) {
  return std::all_of(text.begin(), text.end(), Blank);
}

inline bool Digit(char c) {
  return c >= '0' && c <= '9';
}

struct Range {
  std::size_t begin;
  std::size_t end;
};

// The line around a position, without its line end.
inline Range LineAt(std::string_view source, std::size_t position) {
  const auto before =
      position == 0 ? std::string_view::npos : source.rfind('\n', position - 1);
  const auto begin = before == std::string_view::npos ? 0 : before + 1;
  auto end = std::min(source.find('\n', position), source.size());
  if (end > begin && source[end - 1] == '\r') --end;
  return {begin, end};
}

inline std::string_view LineEnd(std::string_view source) {
  return source.find("\r\n") != std::string_view::npos ? "\r\n" : "\n";
}

enum class Mark : std::uint8_t { kNone, kHeading, kBullet, kNumber };

// The marks that start a line. Positions are offsets in the line.
struct Marks {
  std::size_t quote = 0;
  // Where the heading or list mark starts, after any indentation.
  std::size_t begin = 0;
  // Where the checkbox starts, or the text if there is none.
  std::size_t box = 0;
  std::size_t text = 0;
  Mark mark = Mark::kNone;
  // Heading level or item number.
  int value = 0;

  [[nodiscard]] bool Task() const { return text > box; }
};

inline std::size_t SkipBlanks(std::string_view line, std::size_t at) {
  while (at < line.size() && Blank(line[at])) ++at;
  return at;
}

inline Marks ReadMarks(std::string_view line) {
  Marks marks;
  for (auto at = SkipBlanks(line, 0); at < line.size() && line[at] == '>';
       at = SkipBlanks(line, marks.quote)) {
    marks.quote = at + 1;
    if (marks.quote < line.size() && Blank(line[marks.quote])) ++marks.quote;
  }
  marks.begin = marks.box = marks.text = SkipBlanks(line, marks.quote);
  std::size_t at = marks.begin;
  if (at == line.size()) return marks;
  Mark mark = Mark::kNone;
  if (line[at] == '#') {
    while (at < line.size() && line[at] == '#') ++at;
    marks.value = static_cast<int>(at - marks.begin);
    if (marks.value <= 6) mark = Mark::kHeading;
  } else if (line[at] == '-' || line[at] == '*' || line[at] == '+') {
    ++at;
    mark = Mark::kBullet;
  } else if (Digit(line[at])) {
    while (at < line.size() && Digit(line[at])) ++at;
    if (at - marks.begin <= kMaxDigits && at < line.size() &&
        (line[at] == '.' || line[at] == ')')) {
      std::from_chars(line.data() + marks.begin, line.data() + at, marks.value);
      ++at;
      mark = Mark::kNumber;
    }
  }
  if (mark == Mark::kNone || at == line.size() || !Blank(line[at])) {
    return marks;
  }
  marks.mark = mark;
  marks.box = marks.text = SkipBlanks(line, at);
  if (mark == Mark::kHeading) return marks;
  const auto box = line.substr(marks.box, 4);
  if (box.size() >= 3 && box[0] == '[' && box[2] == ']' &&
      (box[1] == ' ' || box[1] == 'x' || box[1] == 'X') &&
      (box.size() == 3 || Blank(box[3]))) {
    marks.text = SkipBlanks(line, marks.box + 3);
  }
  return marks;
}

struct Change {
  std::size_t begin;
  std::size_t end;
  std::string text;
};

// Collects changes, in order and apart from each other, into one edit.
class Changes {
 public:
  explicit Changes(std::string_view source) : source_(source) {}

  void Add(std::size_t begin, std::size_t end, std::string text) {
    if (source_.substr(begin, end - begin) == text) return;
    changes_.push_back({begin, end, std::move(text)});
  }

  // Where a position ends up; `after` decides about text inserted there.
  [[nodiscard]] std::size_t Map(std::size_t position, bool after) const {
    std::size_t added = 0;
    std::size_t removed = 0;
    for (const Change& change : changes_) {
      if (change.begin > position || (change.begin == position && !after)) {
        break;
      }
      added += change.text.size();
      removed += std::min(change.end, position) - change.begin;
    }
    return position + added - removed;
  }

  [[nodiscard]] std::optional<TextEdit> Edit(std::size_t selection_begin,
                                             std::size_t selection_end) const {
    if (changes_.empty()) return std::nullopt;
    TextEdit edit;
    edit.begin = changes_.front().begin;
    edit.end = changes_.back().end;
    std::size_t at = edit.begin;
    for (const Change& change : changes_) {
      edit.text += source_.substr(at, change.begin - at);
      edit.text += change.text;
      at = change.end;
    }
    edit.selection_begin = selection_begin;
    edit.selection_end = std::max(selection_begin, selection_end);
    return edit;
  }

 private:
  std::string_view source_;
  std::vector<Change> changes_;
};

}  // namespace mandua::markdown::lines
