#include "mandua/vim.h"

#include <algorithm>
#include <cctype>
#include <utility>
#include <vector>

namespace mandua {
namespace {

constexpr auto kNone = std::string_view::npos;
constexpr std::size_t kMaxCount = 10000;
constexpr std::size_t kIndent = 4;
// The terminal editor shows tabs as this glyph.
constexpr std::string_view kShownTab = "⇥";

bool Continuation(char c) {
  return (static_cast<unsigned char>(c) & 0xc0) == 0x80;
}

/** Character and line arithmetic over UTF-8 text with LF or CRLF endings. */
struct Text {
  std::string_view bytes;

  std::size_t Size() const { return bytes.size(); }

  std::size_t Next(std::size_t p) const {
    if (p >= Size()) return Size();
    ++p;
    while (p < Size() && Continuation(bytes[p])) ++p;
    return p;
  }

  std::size_t Prev(std::size_t p) const {
    if (p == 0) return 0;
    --p;
    while (p > 0 && Continuation(bytes[p])) --p;
    return p;
  }

  std::size_t LineStart(std::size_t p) const {
    if (p == 0) return 0;
    const auto at = bytes.rfind('\n', p - 1);
    return at == kNone ? 0 : at + 1;
  }

  // One past the last character of the line, before its ending.
  std::size_t LineEnd(std::size_t p) const {
    auto at = bytes.find('\n', p);
    if (at == kNone) return Size();
    if (at > 0 && bytes[at - 1] == '\r') --at;
    return at;
  }

  std::size_t LineNext(std::size_t p) const {
    const auto at = bytes.find('\n', p);
    return at == kNone ? Size() : at + 1;
  }

  bool EmptyLine(std::size_t p) const {
    return LineStart(p) == p && LineEnd(p) == p;
  }

  // 0 for blanks, 1 for word characters, 2 for punctuation.
  int Class(std::size_t p) const {
    if (p >= Size()) return 0;
    const auto c = static_cast<unsigned char>(bytes[p]);
    if (std::isspace(c) || bytes.substr(p).starts_with(kShownTab)) return 0;
    return c >= 0x80 || std::isalnum(c) || c == '_' ? 1 : 2;
  }

  std::size_t FirstNonBlank(std::size_t p) const {
    auto at = LineStart(p);
    const auto end = LineEnd(at);
    while (at < end && Class(at) == 0) at = Next(at);
    return at;
  }

  // Start of the last line; a final line ending does not start another one.
  std::size_t LastLine() const {
    return LineStart(bytes.ends_with('\n') ? Size() - 1 : Size());
  }

  // Where a Normal mode cursor may rest.
  std::size_t Clamp(std::size_t p) const {
    p = std::min(p, Size());
    if (p == Size() && bytes.ends_with('\n')) --p;
    while (p > 0 && p < Size() && Continuation(bytes[p])) --p;
    const auto start = LineStart(p);
    const auto end = LineEnd(start);
    if (p < end) return p;
    return end > start ? Prev(end) : start;
  }

  std::string Eol() const {
    return bytes.find("\r\n") == kNone ? "\n" : "\r\n";
  }

  std::size_t Column(std::size_t p) const {
    std::size_t column = 0;
    for (auto at = LineStart(p); at < p; at = Next(at)) ++column;
    return column;
  }

  std::size_t AtColumn(std::size_t start, std::size_t column) const {
    const auto end = LineEnd(start);
    auto at = start;
    for (std::size_t i = 0; i < column && at < end; ++i) at = Next(at);
    return at;
  }

  std::size_t NextWord(std::size_t p) const {
    const int kind = Class(p);
    auto at = p;
    while (kind != 0 && at < Size() && Class(at) == kind) at = Next(at);
    while (at < Size() && Class(at) == 0) {
      at = Next(at);
      if (at < Size() && EmptyLine(at)) break;
    }
    return at;
  }

  std::size_t PreviousWord(std::size_t p) const {
    auto at = Prev(p);
    while (at > 0 && Class(at) == 0 && !EmptyLine(at)) at = Prev(at);
    const int kind = Class(at);
    while (kind != 0 && at > 0 && Class(Prev(at)) == kind) at = Prev(at);
    return at;
  }

  // Last character of the word holding p.
  std::size_t RunEnd(std::size_t p) const {
    const int kind = Class(p);
    while (Next(p) < Size() && Class(Next(p)) == kind) p = Next(p);
    return p;
  }

  std::size_t WordEnd(std::size_t p) const {
    auto at = Next(p);
    while (at < Size() && Class(at) == 0) at = Next(at);
    return at < Size() ? RunEnd(at) : p;
  }
};

struct Range {
  std::size_t begin = 0;
  std::size_t end = 0;
  bool linewise = false;
};

struct Motion {
  std::size_t target = 0;
  bool linewise = false;
  bool inclusive = false;
};

enum class Parse { kIncomplete, kInvalid, kDone };

std::optional<Range> Word(const Text& text, std::size_t p, bool around) {
  const auto start = text.LineStart(p);
  const auto end = text.LineEnd(start);
  if (p >= end) return std::nullopt;
  const int kind = text.Class(p);
  Range range{p, p};
  while (range.begin > start && text.Class(text.Prev(range.begin)) == kind) {
    range.begin = text.Prev(range.begin);
  }
  while (range.end < end && text.Class(range.end) == kind) {
    range.end = text.Next(range.end);
  }
  if (!around) return range;
  const auto word_end = range.end;
  while (range.end < end && text.Class(range.end) == 0) {
    range.end = text.Next(range.end);
  }
  if (range.end == word_end) {
    while (range.begin > start && text.Class(text.Prev(range.begin)) == 0) {
      range.begin = text.Prev(range.begin);
    }
  }
  return range;
}

std::optional<Range> Quoted(const Text& text, std::size_t p, char quote,
                            bool around) {
  const auto end = text.LineEnd(text.LineStart(p));
  std::size_t open = kNone;
  for (auto at = text.LineStart(p); at < end; ++at) {
    if (text.bytes[at] != quote) continue;
    if (open == kNone) {
      open = at;
    } else if (at >= p) {
      return around ? Range{open, at + 1} : Range{open + 1, at};
    } else {
      open = kNone;
    }
  }
  return std::nullopt;
}

std::optional<Range> Bracketed(const Text& text, std::size_t p, char open,
                               char close, bool around) {
  if (p >= text.Size()) return std::nullopt;
  std::size_t depth = 0;
  std::size_t first = kNone;
  for (auto at = p + 1; at-- > 0;) {
    if (text.bytes[at] == close && at != p) ++depth;
    if (text.bytes[at] != open) continue;
    if (depth == 0) {
      first = at;
      break;
    }
    --depth;
  }
  if (first == kNone) return std::nullopt;
  depth = 0;
  for (auto at = first + 1; at < text.Size(); ++at) {
    if (text.bytes[at] == open) ++depth;
    if (text.bytes[at] != close) continue;
    if (depth == 0) {
      return around ? Range{first, at + 1} : Range{first + 1, at};
    }
    --depth;
  }
  return std::nullopt;
}

std::optional<Range> TextObject(const Text& text, std::size_t p, char name,
                                bool around) {
  switch (name) {
    case 'w':
      return Word(text, p, around);
    case '"':
    case '\'':
    case '`':
      return Quoted(text, p, name, around);
    case '(':
    case ')':
    case 'b':
      return Bracketed(text, p, '(', ')', around);
    case '[':
    case ']':
      return Bracketed(text, p, '[', ']', around);
    case '{':
    case '}':
    case 'B':
      return Bracketed(text, p, '{', '}', around);
    default:
      return std::nullopt;
  }
}

}  // namespace

/** Parses the pending keys and carries out the command they spell. */
class VimCommand {
 public:
  VimCommand(Vim& vim, std::string_view bytes, std::size_t cursor)
      : vim_(vim), text_{bytes}, cursor_(cursor) {
    result_.handled = true;
    result_.cursor = cursor;
  }

  VimResult Run() {
    const Parse parsed = vim_.mode_ == VimMode::kNormal ? Normal() : Visual();
    if (parsed != Parse::kIncomplete) vim_.pending_.clear();
    Select();
    return std::move(result_);
  }

  // Reports the selection and keeps the visual cursor.
  void Select() {
    result_.selection_begin = result_.selection_end = result_.cursor;
    if (vim_.mode_ == VimMode::kVisual || vim_.mode_ == VimMode::kVisualLine) {
      const auto range = Selection();
      result_.cursor = vim_.cursor_;
      result_.selection_begin = range.begin;
      result_.selection_end = range.end;
    }
  }

 private:
  bool Done() const { return at_ >= vim_.pending_.size(); }

  std::string Read() {
    const std::string_view keys = vim_.pending_;
    const Text pending{keys};
    const auto next = pending.Next(at_);
    std::string key(keys.substr(at_, next - at_));
    at_ = next;
    return key;
  }

  // Returns zero when no count was typed.
  std::size_t Count() {
    std::size_t count = 0;
    while (!Done()) {
      const char c = vim_.pending_[at_];
      if (c < '0' || c > '9' || (c == '0' && count == 0)) break;
      count =
          std::min(count * 10 + static_cast<std::size_t>(c - '0'), kMaxCount);
      ++at_;
    }
    return count;
  }

  Range Selection() const {
    const auto low = std::min(vim_.anchor_, vim_.cursor_);
    const auto high = std::max(vim_.anchor_, vim_.cursor_);
    if (vim_.mode_ == VimMode::kVisualLine) {
      return {text_.LineStart(low), text_.LineNext(high), true};
    }
    return {low, text_.Next(high), false};
  }

  void Enter(VimMode mode) { vim_.mode_ = mode; }

  // Applies an edit and leaves the cursor at a position of the new text.
  void Edit(std::size_t begin, std::size_t end, std::string replacement,
            std::size_t cursor) {
    std::string after(text_.bytes);
    after.replace(begin, end - begin, replacement);
    result_.edit = TextEdit{begin, end, std::move(replacement)};
    result_.cursor =
        vim_.mode_ == VimMode::kInsert ? cursor : Text{after}.Clamp(cursor);
  }

  void Yank(const Range& range) {
    vim_.register_ =
        std::string(text_.bytes.substr(range.begin, range.end - range.begin));
    vim_.register_linewise_ = range.linewise;
    if (range.linewise && !vim_.register_.ends_with('\n')) {
      vim_.register_ += text_.Eol();
    }
  }

  void Delete(const Range& range) {
    Yank(range);
    auto begin = range.begin;
    // Removing the last line also removes the ending that preceded it.
    if (range.linewise && range.end == text_.Size() && begin > 0 &&
        !text_.bytes.substr(0, range.end).ends_with('\n')) {
      begin = text_.LineEnd(text_.LineStart(begin - 1));
    }
    std::string after(text_.bytes);
    after.erase(begin, range.end - begin);
    const Text left{after};
    auto cursor = begin;
    if (range.linewise) {
      cursor = left.FirstNonBlank(std::min(range.begin, left.LastLine()));
    }
    Edit(begin, range.end, "", cursor);
  }

  void Indent(const Range& range, bool outdent) {
    const auto begin = text_.LineStart(range.begin);
    std::string block;
    auto line = begin;
    do {
      const auto next = text_.LineNext(line);
      auto content = text_.bytes.substr(line, next - line);
      if (!outdent) {
        if (text_.LineEnd(line) > line) block.append(kIndent, ' ');
      } else if (content.starts_with('\t')) {
        content.remove_prefix(1);
      } else if (content.starts_with(kShownTab)) {
        content.remove_prefix(kShownTab.size());
      } else {
        for (std::size_t i = 0; i < kIndent && content.starts_with(' '); ++i) {
          content.remove_prefix(1);
        }
      }
      block += content;
      line = next;
    } while (line < range.end);
    std::string after(text_.bytes);
    after.replace(begin, line - begin, block);
    const auto cursor = Text{after}.FirstNonBlank(begin);
    Edit(begin, line, std::move(block), cursor);
  }

  void Operate(char op, const Range& range) {
    Enter(VimMode::kNormal);
    if (op == '>' || op == '<') return Indent(range, op == '<');
    if (op == 'y') {
      Yank(range);
      const bool same_line =
          range.linewise && range.begin == text_.LineStart(cursor_);
      result_.cursor = text_.Clamp(same_line ? cursor_ : range.begin);
      return;
    }
    if (op == 'd') return Delete(range);
    Enter(VimMode::kInsert);
    if (!range.linewise) {
      Yank(range);
      return Edit(range.begin, range.end, "", range.begin);
    }
    // Changing whole lines keeps one line with the first one's indentation.
    Yank(range);
    const auto begin = text_.FirstNonBlank(range.begin);
    auto end = range.end;
    if (end > begin && text_.bytes[end - 1] == '\n') --end;
    if (end > begin && text_.bytes[end - 1] == '\r') --end;
    Edit(begin, end, "", begin);
  }

  Range Lines(std::size_t first, std::size_t last) const {
    return {text_.LineStart(std::min(first, last)),
            text_.LineNext(std::max(first, last)), true};
  }

  std::size_t Down(std::size_t p, std::size_t count) const {
    auto line = text_.LineStart(p);
    while (count-- > 0 && text_.LineNext(line) < text_.Size()) {
      line = text_.LineNext(line);
    }
    return line;
  }

  std::size_t Up(std::size_t p, std::size_t count) const {
    auto line = text_.LineStart(p);
    while (count-- > 0 && line > 0) line = text_.LineStart(line - 1);
    return line;
  }

  std::optional<std::size_t> Find(std::size_t p, const std::string& find,
                                  std::size_t count, bool repeated) const {
    const char kind = find.front();
    std::string_view wanted = find;
    wanted.remove_prefix(1);
    const bool forward = kind == 'f' || kind == 't';
    const bool till = kind == 't' || kind == 'T';
    const auto start = text_.LineStart(p);
    const auto end = text_.LineEnd(start);
    auto at = p;
    // A repeated `t` must not stay in front of the same character.
    if (till && repeated) at = forward ? text_.Next(at) : text_.Prev(at);
    while (count > 0) {
      if (forward ? text_.Next(at) >= end : at <= start) return std::nullopt;
      at = forward ? text_.Next(at) : text_.Prev(at);
      if (text_.bytes.substr(at).starts_with(wanted)) --count;
    }
    if (till) at = forward ? text_.Prev(at) : text_.Next(at);
    return at;
  }

  std::size_t Paragraph(std::size_t p, bool forward) const {
    auto line = text_.LineStart(p);
    bool seen = !text_.EmptyLine(line);
    while (forward ? text_.bytes.find('\n', line) != kNone : line > 0) {
      line = forward ? text_.LineNext(line) : text_.LineStart(line - 1);
      if (!text_.EmptyLine(line)) {
        seen = true;
      } else if (seen) {
        return line;
      }
    }
    return forward ? text_.Size() : 0;
  }

  // Reads a motion starting with `key`; `count` is zero if none was typed.
  Parse Move(const std::string& key, std::size_t p, std::size_t count, char op,
             Motion& motion) {
    const auto times = std::max<std::size_t>(count, 1);
    auto at = p;
    if (key == "h") {
      const auto start = text_.LineStart(p);
      for (auto i = times; i > 0 && at > start; --i) at = text_.Prev(at);
    } else if (key == "l") {
      const auto end = text_.LineEnd(text_.LineStart(p));
      for (auto i = times; i > 0 && at < end; --i) at = text_.Next(at);
    } else if (key == "j" || key == "k") {
      if (p != vim_.column_at_) vim_.column_ = text_.Column(p);
      const auto line = key == "j" ? Down(p, times) : Up(p, times);
      if (line == text_.LineStart(p)) return Parse::kInvalid;
      motion = {text_.AtColumn(line, vim_.column_), true, false};
      vim_.column_at_ = text_.Clamp(motion.target);
      return Parse::kDone;
    } else if (key == "w" && op == 'c' && text_.Class(p) != 0) {
      at = text_.RunEnd(p);
      for (auto i = times - 1; i > 0; --i) at = text_.WordEnd(at);
      motion = {at, false, true};
      return Parse::kDone;
    } else if (key == "w") {
      for (auto i = times; i > 0; --i) at = text_.NextWord(at);
      // An operator stops at the end of the last word's line.
      auto word_end = at;
      while (word_end > p && text_.Class(text_.Prev(word_end)) == 0) {
        word_end = text_.Prev(word_end);
      }
      if (op != 0 && word_end > p &&
          text_.bytes.substr(word_end, at - word_end).find('\n') != kNone) {
        at = text_.LineEnd(text_.LineStart(text_.Prev(word_end)));
      }
    } else if (key == "b") {
      for (auto i = times; i > 0; --i) at = text_.PreviousWord(at);
    } else if (key == "e") {
      for (auto i = times; i > 0; --i) at = text_.WordEnd(at);
      motion = {at, false, true};
      return Parse::kDone;
    } else if (key == "0") {
      at = text_.LineStart(p);
    } else if (key == "^") {
      at = text_.FirstNonBlank(p);
    } else if (key == "$") {
      at = text_.LineEnd(Down(p, times - 1));
      vim_.column_ = kNone;
      vim_.column_at_ = text_.Clamp(at);
    } else if (key == "{" || key == "}") {
      for (auto i = times; i > 0; --i) at = Paragraph(at, key == "}");
    } else if (key == "G" || key == "g") {
      if (key == "g") {
        if (Done()) return Parse::kIncomplete;
        if (Read() != "g") return Parse::kInvalid;
      }
      std::size_t line = 0;
      if (count > 0) {
        line = Down(0, count - 1);
      } else if (key == "G") {
        line = text_.LastLine();
      }
      motion = {text_.FirstNonBlank(line), true, false};
      return Parse::kDone;
    } else if (key == "f" || key == "F" || key == "t" || key == "T" ||
               key == ";" || key == ",") {
      std::string find = vim_.find_;
      const bool repeated = key == ";" || key == ",";
      if (!repeated) {
        if (Done()) return Parse::kIncomplete;
        find = vim_.find_ = key + Read();
      } else if (find.empty()) {
        return Parse::kInvalid;
      }
      if (key == ",") {
        const char kind = find.front();
        find.front() = std::islower(static_cast<unsigned char>(kind))
                           ? static_cast<char>(std::toupper(kind))
                           : static_cast<char>(std::tolower(kind));
      }
      const auto found = Find(p, find, times, repeated);
      if (!found) return Parse::kInvalid;
      const bool forward = find.front() == 'f' || find.front() == 't';
      motion = {*found, false, forward};
      return Parse::kDone;
    } else {
      return Parse::kInvalid;
    }
    motion = {at, false, false};
    return Parse::kDone;
  }

  Parse Operator(char op, std::size_t count) {
    const auto more = Count();
    const auto total =
        std::max<std::size_t>(count, 1) * std::max<std::size_t>(more, 1);
    const auto typed = count > 0 || more > 0 ? total : 0;
    if (Done()) return Parse::kIncomplete;
    const auto key = Read();
    if (key.size() == 1 && key.front() == op) {
      Operate(op, Lines(cursor_, Down(cursor_, total - 1)));
      return Parse::kDone;
    }
    if (key == "i" || key == "a") {
      if (Done()) return Parse::kIncomplete;
      const auto name = Read();
      const auto range = TextObject(text_, cursor_, name.front(), key == "a");
      if (!range) return Parse::kInvalid;
      Operate(op, *range);
      return Parse::kDone;
    }
    Motion motion;
    const auto parsed = Move(key, cursor_, typed, op, motion);
    if (parsed != Parse::kDone) return parsed;
    if (motion.linewise) {
      Operate(op, Lines(cursor_, motion.target));
    } else {
      const auto begin = std::min(cursor_, motion.target);
      auto end = std::max(cursor_, motion.target);
      if (motion.inclusive) end = text_.Next(end);
      Operate(op, {begin, end, false});
    }
    return Parse::kDone;
  }

  void Put(std::size_t count, bool before) {
    if (vim_.register_.empty()) return;
    std::string content;
    for (std::size_t i = 0; i < count; ++i) content += vim_.register_;
    if (vim_.register_linewise_) {
      auto at = before ? text_.LineStart(cursor_) : text_.LineNext(cursor_);
      auto first = at;
      if (at == text_.Size() && !before && !text_.bytes.empty() &&
          !text_.bytes.ends_with('\n')) {
        const auto eol = text_.Eol();
        content.resize(content.size() - eol.size());
        content.insert(0, eol);
        first += eol.size();
      }
      std::string after(text_.bytes);
      after.insert(at, content);
      const auto cursor = Text{after}.FirstNonBlank(first);
      return Edit(at, at, std::move(content), cursor);
    }
    const bool empty = text_.EmptyLine(cursor_);
    const auto at = before || empty ? cursor_ : text_.Next(cursor_);
    std::string after(text_.bytes);
    after.insert(at, content);
    const auto cursor = Text{after}.Prev(at + content.size());
    Edit(at, at, std::move(content), cursor);
  }

  void Join(std::size_t count) {
    const auto begin = text_.LineStart(cursor_);
    auto end = text_.LineEnd(begin);
    std::string joined(text_.bytes.substr(begin, end - begin));
    std::size_t cursor = kNone;
    for (auto i = std::max<std::size_t>(count, 2) - 1; i > 0; --i) {
      if (text_.bytes.find('\n', end) == kNone) break;
      const auto line = text_.LineNext(end);
      const auto from = text_.FirstNonBlank(line);
      end = text_.LineEnd(line);
      cursor = begin + joined.size();
      if (!joined.empty() && joined.back() != ' ' && from < end) joined += ' ';
      joined += text_.bytes.substr(from, end - from);
    }
    if (cursor != kNone) Edit(begin, end, std::move(joined), cursor);
  }

  void Open(bool above) {
    const auto start = text_.LineStart(cursor_);
    const std::string indent(
        text_.bytes.substr(start, text_.FirstNonBlank(start) - start));
    Enter(VimMode::kInsert);
    if (above) {
      return Edit(start, start, indent + text_.Eol(), start + indent.size());
    }
    const auto end = text_.LineEnd(start);
    const auto eol = text_.Eol();
    Edit(end, end, eol + indent, end + eol.size() + indent.size());
  }

  void Insert(std::size_t at) {
    Enter(VimMode::kInsert);
    result_.cursor = at;
  }

  Parse Replace(std::size_t count) {
    if (Done()) return Parse::kIncomplete;
    const auto with = Read();
    const auto limit = text_.LineEnd(text_.LineStart(cursor_));
    auto end = cursor_;
    std::string replacement;
    for (std::size_t i = 0; i < count; ++i) {
      if (end >= limit) return Parse::kInvalid;
      end = text_.Next(end);
      replacement += with;
    }
    const auto cursor = cursor_ + replacement.size() - with.size();
    Edit(cursor_, end, std::move(replacement), cursor);
    return Parse::kDone;
  }

  void ToggleCase(std::size_t count) {
    const auto limit = text_.LineEnd(text_.LineStart(cursor_));
    auto end = cursor_;
    for (std::size_t i = 0; i < count && end < limit; ++i) {
      end = text_.Next(end);
    }
    std::string toggled(text_.bytes.substr(cursor_, end - cursor_));
    for (char& c : toggled) {
      const auto byte = static_cast<unsigned char>(c);
      if (byte >= 0x80) continue;
      c = static_cast<char>(std::islower(byte) ? std::toupper(byte)
                                               : std::tolower(byte));
    }
    if (end > cursor_) Edit(cursor_, end, std::move(toggled), end);
  }

  Parse Normal() {
    const auto count = Count();
    if (Done()) return Parse::kIncomplete;
    auto key = Read();
    const auto times = std::max<std::size_t>(count, 1);
    const char c = key.size() == 1 ? key.front() : '\0';
    const auto line_end = text_.LineEnd(text_.LineStart(cursor_));
    auto forward = cursor_;
    for (auto i = times; i > 0 && forward < line_end; --i) {
      forward = text_.Next(forward);
    }
    switch (c) {
      case 'd':
      case 'c':
      case 'y':
      case '>':
      case '<':
        return Operator(c, count);
      case 'x':
      case 's':
        if (forward > cursor_ || c == 's') {
          Operate(c == 'x' ? 'd' : 'c', {cursor_, forward, false});
        }
        break;
      case 'X': {
        const auto start = text_.LineStart(cursor_);
        auto begin = cursor_;
        for (auto i = times; i > 0 && begin > start; --i) {
          begin = text_.Prev(begin);
        }
        if (begin < cursor_) Delete({begin, cursor_, false});
        break;
      }
      case 'D':
      case 'C':
        Operate(c == 'D' ? 'd' : 'c',
                {cursor_, text_.LineEnd(Down(cursor_, times - 1)), false});
        break;
      case 'S':
      case 'Y':
        Operate(c == 'S' ? 'c' : 'y', Lines(cursor_, Down(cursor_, times - 1)));
        break;
      case 'r':
        return Replace(times);
      case '~':
        ToggleCase(times);
        break;
      case 'J':
        Join(count);
        break;
      case 'p':
      case 'P':
        Put(times, c == 'P');
        break;
      case 'i':
        Insert(cursor_);
        break;
      case 'a':
        Insert(cursor_ < line_end ? text_.Next(cursor_) : cursor_);
        break;
      case 'I':
        Insert(text_.FirstNonBlank(cursor_));
        break;
      case 'A':
        Insert(line_end);
        break;
      case 'o':
      case 'O':
        Open(c == 'O');
        break;
      case 'u':
        result_.history = VimResult::History::kUndo;
        break;
      case 'v':
      case 'V':
        vim_.anchor_ = vim_.cursor_ = text_.Clamp(cursor_);
        Enter(c == 'v' ? VimMode::kVisual : VimMode::kVisualLine);
        break;
      default: {
        Motion motion;
        const auto parsed = Move(key, cursor_, count, 0, motion);
        if (parsed != Parse::kDone) return parsed;
        result_.cursor = text_.Clamp(motion.target);
        break;
      }
    }
    return Parse::kDone;
  }

  Parse Visual() {
    cursor_ = vim_.cursor_;
    result_.cursor = cursor_;
    const auto count = Count();
    if (Done()) return Parse::kIncomplete;
    const auto key = Read();
    const char c = key.size() == 1 ? key.front() : '\0';
    const bool lines = vim_.mode_ == VimMode::kVisualLine;
    switch (c) {
      case 'd':
      case 'x':
        Operate('d', Selection());
        break;
      case 'c':
      case 's':
        Operate('c', Selection());
        break;
      case 'y':
      case '>':
      case '<':
        Operate(c, Selection());
        break;
      case 'p':
      case 'P': {
        const auto range = Selection();
        std::string content = vim_.register_;
        Yank(range);
        Enter(VimMode::kNormal);
        Edit(range.begin, range.end, std::move(content), range.begin);
        break;
      }
      case 'o':
        std::swap(vim_.anchor_, vim_.cursor_);
        result_.cursor = vim_.cursor_;
        break;
      case 'v':
      case 'V': {
        const auto wanted = c == 'v' ? VimMode::kVisual : VimMode::kVisualLine;
        Enter(vim_.mode_ == wanted ? VimMode::kNormal : wanted);
        break;
      }
      case 'i':
      case 'a': {
        if (Done()) return Parse::kIncomplete;
        const auto name = Read();
        const auto range = TextObject(text_, cursor_, name.front(), c == 'a');
        if (!range || range->begin == range->end || lines) {
          return Parse::kInvalid;
        }
        vim_.anchor_ = range->begin;
        vim_.cursor_ = result_.cursor = text_.Prev(range->end);
        break;
      }
      default: {
        Motion motion;
        const auto parsed = Move(key, cursor_, count, 0, motion);
        if (parsed != Parse::kDone) return parsed;
        vim_.cursor_ = result_.cursor = text_.Clamp(motion.target);
        break;
      }
    }
    return Parse::kDone;
  }

  Vim& vim_;
  Text text_;
  std::size_t cursor_;
  std::size_t at_ = 0;
  VimResult result_;
};

std::size_t Vim::Rest(std::string_view text, std::size_t cursor) {
  return Text{text}.Clamp(cursor);
}

VimResult Vim::Key(std::string_view key, std::string_view text,
                   std::size_t cursor) {
  cursor = std::min(cursor, text.size());
  VimResult result;
  result.cursor = result.selection_begin = result.selection_end = cursor;
  const Text buffer{text};
  if (mode_ == VimMode::kInsert) {
    if (key != "<Esc>") return result;
    mode_ = VimMode::kNormal;
    if (cursor > buffer.LineStart(cursor)) cursor = buffer.Prev(cursor);
    result.handled = true;
    result.cursor = result.selection_begin = result.selection_end = cursor;
    return result;
  }
  if (key == "<Esc>") {
    result.handled = !pending_.empty() || mode_ != VimMode::kNormal;
    if (mode_ != VimMode::kNormal) {
      result.cursor = result.selection_begin = result.selection_end = cursor_;
    }
    pending_.clear();
    mode_ = VimMode::kNormal;
    return result;
  }
  if (key == "<C-r>") {
    pending_.clear();
    result.handled = true;
    result.history = VimResult::History::kRedo;
    return result;
  }
  if (key == "<Left>" || key == "<BS>") key = "h";
  if (key == "<Right>") key = "l";
  if (key == "<Up>") key = "k";
  if (key == "<Down>" || key == "<CR>") key = "j";
  if (key.size() > 1 && key.front() == '<' && key.back() == '>') return result;
  pending_ += key;
  return VimCommand(*this, text, cursor).Run();
}

void Vim::Reset() {
  mode_ = VimMode::kNormal;
  pending_.clear();
  column_at_ = kNone;
}

}  // namespace mandua
