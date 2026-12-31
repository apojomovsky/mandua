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

/** @brief What the editing of lines by their marks shares. */
namespace mandua::markdown::lines {

/** @brief Longest number a list item may have. */
inline constexpr std::size_t kMaxDigits = 9;

/** @brief Tells blanks and line ends.
 * @param c Any byte.
 * @return Whether it is one.
 */
inline bool Blank(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

/** @brief Tells whether there is nothing to read in a text.
 * @param text Any text.
 * @return Whether it only has blanks.
 */
inline bool AllBlank(std::string_view text) {
  return std::all_of(text.begin(), text.end(), Blank);
}

/** @brief Tells digits.
 * @param c Any byte.
 * @return Whether it is one.
 */
inline bool Digit(char c) {
  return c >= '0' && c <= '9';
}

/** @brief Part of a note, in bytes. */
struct Range {
  /** @brief Where it starts. */
  std::size_t begin;
  /** @brief Just past it. */
  std::size_t end;
};

/** @brief Finds the line around a position.
 * @param source Note contents.
 * @param position Any position in the line.
 * @return The line, without its line end.
 */
inline Range LineAt(std::string_view source, std::size_t position) {
  const auto before =
      position == 0 ? std::string_view::npos : source.rfind('\n', position - 1);
  const auto begin = before == std::string_view::npos ? 0 : before + 1;
  auto end = std::min(source.find('\n', position), source.size());
  if (end > begin && source[end - 1] == '\r') --end;
  return {begin, end};
}

/** @brief Finds how lines end in a note.
 * @param source Note contents.
 * @return The line end to write.
 */
inline std::string_view LineEnd(std::string_view source) {
  return source.find("\r\n") != std::string_view::npos ? "\r\n" : "\n";
}

/** @brief What starts a line. */
enum class Mark : std::uint8_t {
  /** @brief Only text. */
  kNone,
  /** @brief A heading. */
  kHeading,
  /** @brief An item without number. */
  kBullet,
  /** @brief An item with number. */
  kNumber,
};

/** @brief The marks that start a line. Positions are offsets in the line. */
struct Marks {
  /** @brief Just past the marks of quotes. */
  std::size_t quote = 0;
  /** @brief Where the heading or list mark starts, after any indentation. */
  std::size_t begin = 0;
  /** @brief Where the checkbox starts, or the text if there is none. */
  std::size_t box = 0;
  /** @brief Where the text starts. */
  std::size_t text = 0;
  /** @brief Which one it is. */
  Mark mark = Mark::kNone;
  /** @brief Heading level or item number. */
  int value = 0;

  /** @brief Tells whether it has a checkbox.
   * @return Whether it does.
   */
  [[nodiscard]] bool Task() const { return text > box; }
};

/** @brief Goes past blanks.
 * @param line A line.
 * @param at Where to begin.
 * @return Where the next thing to read is.
 */
inline std::size_t SkipBlanks(std::string_view line, std::size_t at) {
  while (at < line.size() && Blank(line[at])) ++at;
  return at;
}

/** @brief Reads the marks of a line.
 * @param line The line, without its line end.
 * @return What it starts with.
 */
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

/** @brief One replacement. */
struct Change {
  /** @brief Where the replaced text starts. */
  std::size_t begin;
  /** @brief Just past it. */
  std::size_t end;
  /** @brief What replaces it. */
  std::string text;
};

/** @brief Collects changes, in order and apart from each other, into one edit.
 */
class Changes {
 public:
  /** @brief Begins without changes.
   * @param source Note contents, which have to outlive this.
   */
  explicit Changes(std::string_view source) : source_(source) {}

  /** @brief Adds a change, unless it changes nothing.
   * @param begin Where the replaced text starts.
   * @param end Just past it.
   * @param text What replaces it.
   */
  void Add(std::size_t begin, std::size_t end, std::string text) {
    if (source_.substr(begin, end - begin) == text) return;
    changes_.push_back({begin, end, std::move(text)});
  }

  /** @brief Finds where a position ends up.
   * @param position One in the note as it was.
   * @param after Whether it goes after text inserted there.
   * @return The same place afterwards.
   */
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

  /** @brief Joins the changes.
   * @param selection_begin Start of the selection afterwards.
   * @param selection_end End of it.
   * @return One edit, or an empty optional without changes.
   */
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
