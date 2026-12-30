#include "mandua/format.h"

#include <algorithm>
#include <charconv>
#include <utility>
#include <vector>

#include "mandua/live_view.h"

namespace mandua::markdown {
namespace {

// Longest number a list item may have.
constexpr std::size_t kMaxDigits = 9;

bool Blank(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool AllBlank(std::string_view text) {
  return std::all_of(text.begin(), text.end(), Blank);
}

bool Digit(char c) {
  return c >= '0' && c <= '9';
}

bool InWord(char c) {
  return Digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         c == '\'' || static_cast<unsigned char>(c) >= 0x80;
}

struct Range {
  std::size_t begin;
  std::size_t end;
};

// The line around a position, without its line end.
Range LineAt(std::string_view source, std::size_t position) {
  const auto before =
      position == 0 ? std::string_view::npos : source.rfind('\n', position - 1);
  const auto begin = before == std::string_view::npos ? 0 : before + 1;
  auto end = std::min(source.find('\n', position), source.size());
  if (end > begin && source[end - 1] == '\r') --end;
  return {begin, end};
}

std::string_view LineEnd(std::string_view source) {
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

std::size_t SkipBlanks(std::string_view line, std::size_t at) {
  while (at < line.size() && Blank(line[at])) ++at;
  return at;
}

Marks ReadMarks(std::string_view line) {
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

std::vector<Range> Lines(std::string_view source, std::size_t begin,
                         std::size_t end) {
  std::vector<Range> lines;
  for (std::size_t at = begin;;) {
    const Range line = LineAt(source, at);
    if (!lines.empty() && line.begin >= end) break;
    lines.push_back(line);
    const auto next = source.find('\n', line.end);
    if (next == std::string_view::npos) break;
    at = next + 1;
  }
  return lines;
}

std::string_view Part(std::string_view source, Range range) {
  return source.substr(range.begin, range.end - range.begin);
}

bool Has(const Marks& marks, Format format) {
  switch (format) {
    case Format::kTitle:
      return marks.mark == Mark::kHeading && marks.value == 1;
    case Format::kSubtitle:
      return marks.mark == Mark::kHeading && marks.value == 2;
    case Format::kSection:
      return marks.mark == Mark::kHeading && marks.value == 3;
    case Format::kBullets:
      return marks.mark == Mark::kBullet && !marks.Task();
    case Format::kNumbers:
      return marks.mark == Mark::kNumber && !marks.Task();
    case Format::kTasks:
      return marks.Task();
    case Format::kQuote:
      return marks.quote > 0;
    default:
      return false;
  }
}

std::string MarkFor(Format format, int number) {
  switch (format) {
    case Format::kTitle:
      return "# ";
    case Format::kSubtitle:
      return "## ";
    case Format::kSection:
      return "### ";
    case Format::kBullets:
      return "- ";
    case Format::kNumbers:
      return std::to_string(number) + ". ";
    case Format::kTasks:
      return "- [ ] ";
    default:
      return "";
  }
}

std::optional<TextEdit> MarkLines(Format format, std::string_view source,
                                  std::size_t begin, std::size_t end) {
  auto lines = Lines(source, begin, end);
  const auto blank = [&](Range line) {
    return AllBlank(Part(source, line));
  };
  const bool only_blank = std::all_of(lines.begin(), lines.end(), blank);
  const bool remove = format == Format::kText ||
                      std::all_of(lines.begin(), lines.end(), [&](Range line) {
                        return (blank(line) && !only_blank) ||
                               Has(ReadMarks(Part(source, line)), format);
                      });
  int number = 1;
  if (format == Format::kNumbers && lines.front().begin > 0) {
    const auto above =
        ReadMarks(Part(source, LineAt(source, lines.front().begin - 1)));
    if (above.mark == Mark::kNumber) number = above.value + 1;
  }
  Changes changes(source);
  for (const Range line : lines) {
    const Marks marks = ReadMarks(Part(source, line));
    if (format == Format::kQuote) {
      if (!remove) {
        changes.Add(line.begin, line.begin, "> ");
      } else if (marks.quote > 0) {
        const auto sign = source.find('>', line.begin);
        const bool spaced = sign + 1 < line.end && Blank(source[sign + 1]);
        changes.Add(line.begin, sign + (spaced ? 2 : 1), "");
      }
      continue;
    }
    if (blank(line) && !only_blank) continue;
    // A finished task stays finished.
    if (!remove && Has(marks, format) && format != Format::kNumbers) continue;
    changes.Add(line.begin + marks.begin, line.begin + marks.text,
                remove ? "" : MarkFor(format, number++));
  }
  return changes.Edit(changes.Map(begin, /*after=*/true),
                      changes.Map(end, /*after=*/true));
}

std::size_t RunBefore(std::string_view source, std::size_t at, char c) {
  std::size_t count = 0;
  while (count < at && source[at - count - 1] == c) ++count;
  return count;
}

std::size_t RunAfter(std::string_view source, std::size_t at, char c) {
  std::size_t count = 0;
  while (at + count < source.size() && source[at + count] == c) ++count;
  return count;
}

// The symbols right around a range that belong to a format; zero if it is not
// there.
std::size_t Around(Format format, std::string_view source, Range range) {
  if (range.begin == 0) return 0;
  const char c = source[range.begin - 1];
  if (format == Format::kCode ? c != '`' : c != '*' && c != '_') return 0;
  const auto run = std::min(RunBefore(source, range.begin, c),
                            RunAfter(source, range.end, c));
  if (format == Format::kCode) return run;
  if (format == Format::kBold) return run >= 2 ? 2 : 0;
  return run % 2 == 1 ? 1 : 0;
}

bool Styled(Format format, const ByteStyle& byte) {
  if (format == Format::kBold) return byte.bold;
  if (format == Format::kItalic) return byte.italic;
  if (format == Format::kCode) return byte.look == Look::kCode;
  return byte.link;
}

// Leaves out blanks and symbols at both ends.
Range Trim(Format format, std::string_view source, Range range) {
  while (range.begin < range.end && Blank(source[range.begin])) ++range.begin;
  while (range.begin < range.end && Blank(source[range.end - 1])) --range.end;
  const auto symbol = [format](char c) {
    if (format == Format::kLink) return false;
    return format == Format::kCode ? c == '`' : c == '*' || c == '_';
  };
  while (range.end - range.begin > 2 && symbol(source[range.begin]) &&
         source[range.begin] == source[range.end - 1]) {
    ++range.begin;
    --range.end;
  }
  return range;
}

Range WordAt(std::string_view source, std::size_t at) {
  Range word{at, at};
  while (word.begin > 0 && InWord(source[word.begin - 1])) --word.begin;
  while (word.end < source.size() && InWord(source[word.end])) ++word.end;
  return word;
}

// Whether a range has a format throughout; if so, widens it to all of it.
bool Extend(Format format, std::string_view source, const LiveView& view,
            Range& range) {
  for (std::size_t i = range.begin; i < range.end; ++i) {
    if (!Blank(source[i]) && view.bytes[i].look != Look::kHidden &&
        !Styled(format, view.bytes[i])) {
      return false;
    }
  }
  if (!Styled(format, view.bytes[range.begin])) return false;
  while (range.begin > 0 && Styled(format, view.bytes[range.begin - 1])) {
    --range.begin;
  }
  while (range.end < source.size() && Styled(format, view.bytes[range.end])) {
    ++range.end;
  }
  return true;
}

std::string Symbols(Format format, std::string_view text) {
  if (format == Format::kBold) return "**";
  if (format == Format::kItalic) return "*";
  return text.find('`') == std::string_view::npos ? "`" : "``";
}

std::optional<TextEdit> Emphasize(Format format, std::string_view source,
                                  std::size_t begin, std::size_t end) {
  std::vector<Range> parts;
  if (begin == end) {
    const Range word = WordAt(source, begin);
    if (word.begin == word.end) {
      const auto symbols = Around(format, source, word);
      const auto wrap = Symbols(format, "");
      TextEdit edit{begin - symbols, begin + symbols,
                    symbols > 0 ? "" : wrap + wrap, 0, 0};
      edit.selection_begin = edit.selection_end =
          symbols > 0 ? edit.begin : begin + wrap.size();
      return edit;
    }
    parts.push_back(word);
  } else {
    for (const Range line : Lines(source, begin, end)) {
      const auto text = line.begin + ReadMarks(Part(source, line)).text;
      const Range part =
          Trim(format, source,
               {std::max(begin, text),
                std::max(std::max(begin, text), std::min(end, line.end))});
      if (part.begin < part.end) parts.push_back(part);
    }
  }
  if (parts.empty()) return std::nullopt;
  const LiveView view = ViewLive(source);
  std::vector<Range> whole = parts;
  std::vector<bool> styled;
  for (Range& part : whole) {
    styled.push_back(Extend(format, source, view, part));
  }
  const bool remove =
      std::find(styled.begin(), styled.end(), false) == styled.end();
  Changes changes(source);
  std::size_t done = 0;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    if (remove) {
      const auto symbols = Around(format, source, whole[i]);
      // Several parts may share one emphasis.
      if (symbols == 0 || whole[i].begin < done) continue;
      changes.Add(whole[i].begin - symbols, whole[i].begin, "");
      changes.Add(whole[i].end, whole[i].end + symbols, "");
      done = whole[i].end + symbols;
    } else if (!styled[i]) {
      const auto wrap = Symbols(format, Part(source, parts[i]));
      changes.Add(parts[i].begin, parts[i].begin, wrap);
      changes.Add(parts[i].end, parts[i].end, wrap);
    }
  }
  if (begin == end) {
    const auto cursor = changes.Map(begin, begin < parts.front().end);
    return changes.Edit(cursor, cursor);
  }
  return changes.Edit(changes.Map(parts.front().begin, /*after=*/true),
                      changes.Map(parts.back().end, /*after=*/false));
}

std::optional<TextEdit> Fence(std::string_view source, std::size_t begin,
                              std::size_t end) {
  const auto lines = Lines(source, begin, end);
  const Range first = lines.front();
  const Range last = lines.back();
  const auto next = source.find('\n', last.end);
  Changes changes(source);
  if (first.begin > 0 && next != std::string_view::npos) {
    const Range above = LineAt(source, first.begin - 1);
    const Range below = LineAt(source, next + 1);
    if (Part(source, above).starts_with("```") &&
        Part(source, below) == "```") {
      changes.Add(above.begin, first.begin, "");
      changes.Add(last.end, below.end, "");
      return changes.Edit(changes.Map(begin, /*after=*/true),
                          changes.Map(std::min(end, last.end), false));
    }
  }
  const std::string line_end(LineEnd(source));
  changes.Add(first.begin, first.begin, "```" + line_end);
  changes.Add(last.end, last.end, line_end + "```");
  return changes.Edit(changes.Map(begin, /*after=*/true),
                      changes.Map(std::min(end, last.end), false));
}

std::optional<TextEdit> LinkTo(std::string_view source, std::size_t begin,
                               std::size_t end) {
  const Range part = begin == end ? WordAt(source, begin)
                                  : Trim(Format::kLink, source, {begin, end});
  const auto text = Part(source, part);
  if (text.find('\n') != std::string_view::npos) return std::nullopt;
  if (text.empty()) {
    return TextEdit{begin, begin, "[]()", begin + 1, begin + 1};
  }
  const LiveView view = ViewLive(source);
  if (view.bytes[part.begin].look == Look::kHidden) return std::nullopt;
  Range whole = part;
  if (Extend(Format::kLink, source, view, whole)) {
    const auto close = source.find(')', whole.end);
    if (whole.begin > 0 && source[whole.begin - 1] == '[' &&
        source.substr(whole.end, 2) == "](" &&
        close != std::string_view::npos) {
      Changes changes(source);
      changes.Add(whole.begin - 1, whole.begin, "");
      changes.Add(whole.end, close + 1, "");
      return changes.Edit(
          changes.Map(begin == end ? begin : part.begin, /*after=*/true),
          changes.Map(begin == end ? begin : part.end, /*after=*/false));
    }
    if (whole.begin > 0 && source[whole.begin - 1] == '[') return std::nullopt;
  }
  if (text.starts_with("https://") || text.starts_with("http://")) {
    return TextEdit{part.begin, part.end, "[](" + std::string(text) + ")",
                    part.begin + 1, part.begin + 1};
  }
  const auto cursor = part.end + 3;
  return TextEdit{part.begin, part.end, "[" + std::string(text) + "]()", cursor,
                  cursor};
}

}  // namespace

TextEdit EditBetween(std::string_view before, std::string_view after,
                     std::size_t cursor) {
  // Whether a letter begins at a place, or the text ends.
  const auto whole = [](std::string_view text, std::size_t at) {
    return at >= text.size() ||
           (static_cast<unsigned char>(text[at]) & 0xC0) != 0x80;
  };
  const std::size_t most = std::min(before.size(), after.size());
  std::size_t begin = 0;
  while (begin < most && before[begin] == after[begin]) ++begin;
  while (begin > 0 && !(whole(before, begin) && whole(after, begin))) --begin;
  std::size_t tail = 0;
  while (tail < most - begin &&
         before[before.size() - 1 - tail] == after[after.size() - 1 - tail]) {
    ++tail;
  }
  while (tail > 0 && !whole(before, before.size() - tail)) --tail;
  TextEdit edit;
  edit.begin = begin;
  edit.end = before.size() - tail;
  edit.text = after.substr(begin, after.size() - tail - begin);
  if (cursor >= edit.end) {
    cursor = cursor - edit.end + begin + edit.text.size();
  } else {
    cursor = std::min(cursor, begin + edit.text.size());
  }
  edit.selection_begin = edit.selection_end = cursor;
  return edit;
}

std::optional<TextEdit> ApplyFormat(Format format, std::string_view source,
                                    std::size_t begin, std::size_t end) {
  switch (format) {
    case Format::kBold:
    case Format::kItalic:
      return Emphasize(format, source, begin, end);
    case Format::kCode:
      if (source.substr(begin, end - begin).find('\n') ==
          std::string_view::npos) {
        return Emphasize(format, source, begin, end);
      }
      return Fence(source, begin, end);
    case Format::kLink:
      return LinkTo(source, begin, end);
    default:
      return MarkLines(format, source, begin, end);
  }
}

std::optional<TextEdit> ContinueLine(std::string_view source,
                                     std::size_t cursor) {
  const Range line = LineAt(source, cursor);
  const auto text = Part(source, line);
  const Marks marks = ReadMarks(text);
  const bool item = marks.mark == Mark::kBullet || marks.mark == Mark::kNumber;
  if ((!item && marks.quote == 0) || cursor < line.begin + marks.text) {
    return std::nullopt;
  }
  const LiveView view = ViewLive(source);
  if (view.bytes[line.begin].look == Look::kCodeBlock) return std::nullopt;

  if (AllBlank(text.substr(marks.text))) {
    // A blank line is left, so what follows is not part of it either. When
    // only the end of this line follows, that end is the blank line's own.
    const auto keep = line.begin + (item ? marks.quote : 0);
    const std::string left(LineEnd(source));
    const bool more =
        line.end == source.size() || line.end + left.size() < source.size();
    return more ? TextEdit{keep, line.end, left, keep + left.size(),
                           keep + left.size()}
                : TextEdit{keep, line.end, "", keep + left.size(),
                           keep + left.size()};
  }
  const std::string line_end(LineEnd(source));
  std::string added = line_end + std::string(text.substr(0, marks.begin));
  if (marks.mark == Mark::kBullet) {
    added += text.substr(marks.begin, marks.box - marks.begin);
  } else if (marks.mark == Mark::kNumber) {
    const auto digits = text.find_first_not_of("0123456789", marks.begin);
    added += std::to_string(marks.value + 1);
    added += text.substr(digits, marks.box - digits);
  }
  if (marks.Task()) added += "[ ] ";
  Changes changes(source);
  changes.Add(cursor, cursor, added);
  // Items below that counted on from this one keep doing so.
  int expected = marks.value + 1;
  for (auto next = source.find('\n', line.end);
       marks.mark == Mark::kNumber && next != std::string_view::npos;) {
    const Range below = LineAt(source, next + 1);
    const auto content = Part(source, below);
    const Marks other = ReadMarks(content);
    if (other.quote != marks.quote || other.begin < marks.begin ||
        AllBlank(content.substr(other.quote))) {
      break;
    }
    if (other.begin == marks.begin) {
      if (other.mark != Mark::kNumber || other.value != expected) break;
      const auto at = below.begin + other.begin;
      const auto digits = source.find_first_not_of("0123456789", at);
      changes.Add(at, digits, std::to_string(++expected));
    }
    next = source.find('\n', below.end);
  }
  const auto after = cursor + added.size();
  return changes.Edit(after, after);
}

Format TextStyleAt(std::string_view source, std::size_t position) {
  const Marks marks = ReadMarks(Part(source, LineAt(source, position)));
  if (marks.mark != Mark::kHeading) return Format::kText;
  if (marks.value == 1) return Format::kTitle;
  return marks.value == 2 ? Format::kSubtitle : Format::kSection;
}

}  // namespace mandua::markdown
