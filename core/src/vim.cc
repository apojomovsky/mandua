#include "mandua/vim.h"

#include <algorithm>
#include <cctype>
#include <utility>
#include <vector>

#include "mandua/language.h"
#include "mandua/text.h"

namespace mandua {
namespace {

constexpr auto kNone = std::string_view::npos;
constexpr std::size_t kMaxCount = 10000;
constexpr std::size_t kIndent = 4;
// Each opening bracket comes right before its closing one.
constexpr std::string_view kBrackets = "()[]{}";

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
    if (std::isspace(c)) return 0;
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

// A `:` command split into the lines it covers and the rest.
struct Ex {
  std::size_t first = 0;
  std::size_t last = 0;
  bool ranged = false;
  std::string_view command;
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

struct ExName {
  std::string_view name;
  CommandId id;
};
// The names of Vim, whole and as short as people type them.
constexpr ExName kExNames[] = {
    {"w", CommandId::kSave},
    {"write", CommandId::kSave},
    {"up", CommandId::kSave},
    {"update", CommandId::kSave},
    {"wa", CommandId::kSave},
    {"wall", CommandId::kSave},
    {"q", CommandId::kCloseTab},
    {"quit", CommandId::kCloseTab},
    {"wq", CommandId::kCloseTab},
    {"x", CommandId::kCloseTab},
    {"xit", CommandId::kCloseTab},
    {"clo", CommandId::kCloseTab},
    {"close", CommandId::kCloseTab},
    {"bd", CommandId::kCloseTab},
    {"bdelete", CommandId::kCloseTab},
    {"tabc", CommandId::kCloseTab},
    {"tabclose", CommandId::kCloseTab},
    {"on", CommandId::kCloseOthers},
    {"only", CommandId::kCloseOthers},
    {"tabo", CommandId::kCloseOthers},
    {"tabonly", CommandId::kCloseOthers},
    {"qa", CommandId::kQuit},
    {"qall", CommandId::kQuit},
    {"wqa", CommandId::kQuit},
    {"wqall", CommandId::kQuit},
    {"xa", CommandId::kQuit},
    {"xall", CommandId::kQuit},
    {"e", CommandId::kQuickOpen},
    {"edit", CommandId::kQuickOpen},
    {"fin", CommandId::kQuickOpen},
    {"find", CommandId::kQuickOpen},
    {"b", CommandId::kQuickOpen},
    {"buffer", CommandId::kQuickOpen},
    {"ls", CommandId::kQuickOpen},
    {"buffers", CommandId::kQuickOpen},
    {"ene", CommandId::kNewNote},
    {"enew", CommandId::kNewNote},
    {"new", CommandId::kNewNote},
    {"tabnew", CommandId::kNewNote},
    {"bn", CommandId::kNextTab},
    {"bnext", CommandId::kNextTab},
    {"tabn", CommandId::kNextTab},
    {"tabnext", CommandId::kNextTab},
    {"bp", CommandId::kPreviousTab},
    {"bprevious", CommandId::kPreviousTab},
    {"tabp", CommandId::kPreviousTab},
    {"tabprevious", CommandId::kPreviousTab},
    {"sp", CommandId::kSplitDown},
    {"split", CommandId::kSplitDown},
    {"vs", CommandId::kSplitRight},
    {"vsplit", CommandId::kSplitRight},
    {"u", CommandId::kUndo},
    {"undo", CommandId::kUndo},
    {"red", CommandId::kRedo},
    {"redo", CommandId::kRedo},
    {"h", CommandId::kPalette},
    {"help", CommandId::kPalette},
    // What Vim lacks.
    {"pdf", CommandId::kExportPdf},
    {"preview", CommandId::kPreview},
    {"sync", CommandId::kSync},
    {"settings", CommandId::kSettings},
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
    if (parsed == Parse::kDone && refused_) {
      vim_ = *std::move(refused_);
      vim_.pending_.clear();
      result_ = {};
      result_.handled = true;
      result_.cursor = cursor_;
      result_.message = Tr("Only the clipboard register, \"+, is available");
    } else if (parsed == Parse::kDone && !repeated_) {
      Remember();
    }
    Select();
    return std::move(result_);
  }

  // Leaves everything as it is.
  VimResult Finish() {
    Select();
    return std::move(result_);
  }

  // Runs what was typed after `:`.
  VimResult RunEx(std::string_view typed) {
    const auto ex = ParseRange(typed);
    Enter(VimMode::kNormal);
    if (!ex) {
      result_.message = Tr("Not a command: {0}", typed);
    } else if (ex->command.empty()) {
      result_.cursor = text_.Clamp(text_.FirstNonBlank(ex->last));
    } else if (ex->command.size() > 2 && ex->command.front() == 's' &&
               std::ispunct(static_cast<unsigned char>(ex->command[1]))) {
      Substitute(*ex);
    } else {
      RunTyped(ex->ranged ? "" : ex->command, typed);
    }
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
  // Keeps a change for `.`, and the text for finding out what gets typed.
  void Remember() {
    const bool inserting = vim_.mode_ == VimMode::kInsert;
    if (!result_.edit && !inserting) return;
    vim_.change_ = shape_;
    vim_.change_.keys = keys_;
    vim_.change_.count = shape_.lines > 0 ? 0 : count_;
    if (!inserting) return;
    vim_.insert_text_ = text_.bytes;
    if (const auto& edit = result_.edit) {
      vim_.insert_text_.replace(edit->begin, edit->end - edit->begin,
                                edit->text);
    }
    vim_.insert_at_ = result_.cursor;
  }

  // Carries out the last change again, typing included, as a single edit.
  Parse Repeat(std::size_t count) {
    auto change = vim_.change_;
    if (change.keys.empty()) return Parse::kInvalid;
    if (count > 0) change.count = count;
    vim_.pending_ = change.keys;
    if (change.lines > 0) {
      vim_.mode_ = change.linewise ? VimMode::kVisualLine : VimMode::kVisual;
      vim_.anchor_ = vim_.cursor_ = text_.Clamp(cursor_);
      if (change.lines > 1) vim_.cursor_ = Down(cursor_, change.lines - 1);
      for (std::size_t i = 1; i < change.characters; ++i) {
        const auto next = text_.Next(vim_.cursor_);
        if (next >= text_.LineEnd(vim_.cursor_)) break;
        vim_.cursor_ = next;
      }
    } else if (change.count > 0) {
      vim_.pending_.insert(0, std::to_string(change.count));
    }
    VimCommand again(vim_, text_.bytes, cursor_);
    again.repeated_ = true;
    result_ = again.Run();
    repeated_ = true;
    if (vim_.mode_ == VimMode::kInsert) {
      if (!result_.edit) {
        result_.edit = TextEdit{result_.cursor, result_.cursor, ""};
      }
      auto& edit = *result_.edit;
      edit.text.insert(result_.cursor - edit.begin, change.inserted);
      std::string after(text_.bytes);
      after.replace(edit.begin, edit.end - edit.begin, edit.text);
      const Text changed{after};
      const auto end = result_.cursor + change.inserted.size();
      result_.cursor = end > changed.LineStart(end) ? changed.Prev(end) : end;
    }
    Enter(VimMode::kNormal);
    vim_.change_ = std::move(change);
    return Parse::kDone;
  }

  std::optional<Ex> ParseRange(std::string_view typed) const {
    Ex ex{text_.LineStart(cursor_), text_.LineStart(cursor_), false, typed};
    const auto address = [&]() -> std::optional<std::size_t> {
      auto& rest = ex.command;
      if (rest.starts_with("'<") || rest.starts_with("'>")) {
        const auto [low, high] = std::minmax(vim_.anchor_, vim_.cursor_);
        const auto at = std::min(rest[1] == '<' ? low : high, text_.Size());
        rest.remove_prefix(2);
        return text_.LineStart(at);
      }
      if (rest.starts_with('.') || rest.starts_with('$')) {
        const bool here = rest.front() == '.';
        rest.remove_prefix(1);
        return here ? text_.LineStart(cursor_) : text_.LastLine();
      }
      std::size_t digits = 0;
      std::size_t line = 0;
      while (digits < rest.size() && rest[digits] >= '0' &&
             rest[digits] <= '9') {
        line =
            std::min(line * 10 + static_cast<std::size_t>(rest[digits] - '0'),
                     text_.Size() + 1);
        ++digits;
      }
      if (digits == 0) return std::nullopt;
      rest.remove_prefix(digits);
      return Down(0, line > 0 ? line - 1 : 0);
    };
    if (typed.starts_with('%')) {
      ex.command.remove_prefix(1);
      ex.first = 0;
      ex.last = text_.LastLine();
      ex.ranged = true;
      return ex;
    }
    if (const auto first = address()) {
      ex.first = ex.last = *first;
      ex.ranged = true;
      if (ex.command.starts_with(',')) {
        ex.command.remove_prefix(1);
        const auto last = address();
        if (!last) return std::nullopt;
        ex.last = *last;
        if (ex.last < ex.first) std::swap(ex.first, ex.last);
      }
    }
    return ex;
  }

  void RunTyped(std::string_view command, std::string_view typed) {
    try {
      result_.command = CommandTyped(command);
      if (!result_.command) {
        result_.message = Tr("Not a command: {0}", typed);
      }
    } catch (const std::invalid_argument& error) {
      result_.message = error.what();
    }
  }

  // `s/old/new/flags`, where any punctuation can stand for the slash.
  void Substitute(const Ex& ex) {
    const char separator = ex.command[1];
    std::string parts[3];
    std::size_t part = 0;
    for (std::size_t i = 2; i < ex.command.size(); ++i) {
      const char c = ex.command[i];
      if (c == '\\' && i + 1 < ex.command.size() &&
          (ex.command[i + 1] == separator || ex.command[i + 1] == '\\')) {
        parts[part] += ex.command[++i];
      } else if (c == separator && part < 2) {
        ++part;
      } else {
        parts[part] += c;
      }
    }
    const auto& [old, with, flags] = parts;
    if (const auto at = flags.find_first_not_of("gi"); at != kNone) {
      result_.message = Tr("Only the flags g and i are available");
      return;
    }
    if (old.empty()) {
      result_.message = Tr("Nothing to replace");
      return;
    }
    const bool all = flags.find('g') != kNone;
    const bool fold = flags.find('i') != kNone;
    const auto end = text_.LineNext(ex.last);
    const auto original = text_.bytes.substr(ex.first, end - ex.first);
    const std::string haystack =
        fold ? FoldCase(original) : std::string(original);
    const std::string needle = fold ? FoldCase(old) : old;
    std::string replaced;
    std::size_t copied = 0;
    std::size_t count = 0;
    std::size_t last_line = 0;
    for (auto at = haystack.find(needle); at != kNone;) {
      replaced += original.substr(copied, at - copied);
      // Counted in the new text, which the cursor has to fit.
      last_line = replaced.size();
      replaced += with;
      copied = at + needle.size();
      ++count;
      auto from = copied;
      if (!all) {
        const auto line_end = haystack.find('\n', copied);
        if (line_end == kNone) break;
        from = line_end + 1;
      }
      at = haystack.find(needle, from);
    }
    if (count == 0) {
      result_.message = Tr("Not found: {0}", old);
      return;
    }
    replaced += original.substr(copied);
    std::string after(text_.bytes);
    after.replace(ex.first, end - ex.first, replaced);
    const auto cursor = Text{after}.FirstNonBlank(ex.first + last_line);
    Edit(ex.first, end, std::move(replaced), cursor);
    result_.message = Trn(count, "{0} replacement", "{0} replacements");
  }

  bool Done() const { return at_ >= vim_.pending_.size(); }

  std::string Read() {
    const std::string_view keys = vim_.pending_;
    const Text pending{keys};
    const auto next = pending.Next(at_);
    std::string key(keys.substr(at_, next - at_));
    at_ = next;
    keys_ += key;
    return key;
  }

  // Reads `"` and a register name before a command, if there.
  Parse ReadRegister() {
    if (Done() || vim_.pending_[at_] != '"') return Parse::kDone;
    Read();
    if (Done()) return Parse::kIncomplete;
    const auto name = Read();
    clipboard_ = name == "+" || name == "*";
    if (!clipboard_ && name != "\"") refused_ = vim_;
    return Parse::kDone;
  }

  Vim::Register Stored() const {
    if (!clipboard_ || !vim_.read_clipboard_) return vim_.register_;
    Vim::Register stored;
    const auto eol = text_.Eol();
    for (const char c : vim_.read_clipboard_()) {
      if (c == '\n') {
        stored.text += eol;
      } else if (c != '\r') {
        stored.text += c;
      }
    }
    stored.linewise = stored.text.ends_with('\n');
    return stored;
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
    if (count > 0) {
      count_ = std::min(std::max<std::size_t>(count_, 1) * count, kMaxCount);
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
    auto& kept = vim_.register_;
    kept.text = text_.bytes.substr(range.begin, range.end - range.begin);
    kept.linewise = range.linewise;
    if (range.linewise && !kept.text.ends_with('\n')) kept.text += text_.Eol();
    if (clipboard_ && !refused_ && vim_.write_clipboard_) {
      vim_.write_clipboard_(kept.text);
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

  // Finds the last search again; the note is searched all around.
  std::optional<std::size_t> Match(std::size_t p, std::size_t count,
                                   bool same_way) {
    const auto& search = vim_.search_;
    if (search.text.empty()) return std::nullopt;
    const std::string folded = FoldCase(search.text);
    const bool fold = search.whole_word || folded == search.text;
    const std::string all = fold ? FoldCase(text_.bytes) : std::string();
    const std::string_view text = fold ? std::string_view(all) : text_.bytes;
    const std::string_view wanted = fold ? folded : search.text;
    const auto fits = [&](std::size_t at) {
      const auto end = at + wanted.size();
      return !search.whole_word ||
             ((at == 0 || text_.Class(text_.Prev(at)) != 1) &&
              text_.Class(end) != 1);
    };
    const bool forward = search.forward == same_way;
    for (; count > 0; --count) {
      bool wrapped = false;
      auto from = p;
      std::size_t at = kNone;
      do {
        if (forward) {
          at = text.find(wanted, wrapped ? 0 : from + 1);
        } else if (wrapped || from > 0) {
          at = text.rfind(wanted, wrapped ? kNone : from - 1);
        }
        // Past the end once, the search goes on from the other one.
        while (at != kNone && !fits(at)) {
          at = forward  ? text.find(wanted, at + 1)
               : at > 0 ? text.rfind(wanted, at - 1)
                        : kNone;
        }
        if (at != kNone || wrapped) break;
        wrapped = true;
      } while (true);
      if (at == kNone) {
        result_.message = Tr("Not found: {0}", search.text);
        return std::nullopt;
      }
      p = at;
    }
    return p;
  }

  // The bracket paired with the first one at or after p on its line.
  std::optional<std::size_t> Pair(std::size_t p) const {
    const auto at = text_.bytes.find_first_of(kBrackets, p);
    if (at == kNone || at >= text_.LineEnd(p)) return std::nullopt;
    const auto index = kBrackets.find(text_.bytes[at]);
    const char same = kBrackets[index];
    const char other = kBrackets[index ^ 1];
    const bool forward = index % 2 == 0;
    std::size_t depth = 0;
    for (auto i = at; i < text_.Size(); i = forward ? i + 1 : i - 1) {
      if (text_.bytes[i] == same) ++depth;
      if (text_.bytes[i] == other && --depth == 0) return i;
      if (!forward && i == 0) break;
    }
    return std::nullopt;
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
    } else if (key == "/" || key == "?") {
      // What was typed so far waits for the search to end.
      vim_.prompt_ = key;
      vim_.pending_.pop_back();
      return Parse::kIncomplete;
    } else if (key == "n" || key == "N" || key == "*" || key == "#") {
      if (key == "*" || key == "#") {
        const auto end = text_.LineEnd(text_.LineStart(p));
        while (at < end && text_.Class(at) != 1) at = text_.Next(at);
        const auto word = Word(text_, at, false);
        if (!word) return Parse::kInvalid;
        vim_.search_ = {std::string(text_.bytes.substr(
                            word->begin, word->end - word->begin)),
                        key == "*", true};
        at = word->begin;
      }
      const auto found = Match(at, times, key != "N");
      if (!found) return Parse::kInvalid;
      at = *found;
    } else if (key == "%") {
      const auto pair = Pair(p);
      if (!pair) return Parse::kInvalid;
      motion = {*pair, false, true};
      return Parse::kDone;
    } else {
      return Parse::kInvalid;
    }
    motion = {at, false, false};
    return Parse::kDone;
  }

  Parse Operator(char op) {
    Count();
    const auto typed = count_;
    const auto total = std::max<std::size_t>(typed, 1);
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
    const auto stored = Stored();
    if (stored.text.empty()) return;
    std::string content;
    for (std::size_t i = 0; i < count; ++i) content += stored.text;
    if (stored.linewise) {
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
    Count();
    if (ReadRegister() != Parse::kDone) return Parse::kIncomplete;
    Count();
    const auto count = count_;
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
        return Operator(c);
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
      case '.':
        return Repeat(count);
      case ':':
        vim_.prompt_ = ":";
        break;
      case 'Z': {
        if (Done()) return Parse::kIncomplete;
        const auto next = Read();
        if (next != "Z" && next != "Q") return Parse::kInvalid;
        RunTyped(next == "Z" ? "x" : "q!", "ZQ");
        break;
      }
      case 'g':
        if (Done()) return Parse::kIncomplete;
        if (const auto id = AfterG(vim_.pending_[at_])) {
          Read();
          result_.command = TypedCommand{*id};
          break;
        }
        return MoveBy(key, count);
      case 'u':
        result_.history = VimResult::History::kUndo;
        break;
      case 'v':
      case 'V':
        vim_.anchor_ = vim_.cursor_ = text_.Clamp(cursor_);
        Enter(c == 'v' ? VimMode::kVisual : VimMode::kVisualLine);
        break;
      default:
        return MoveBy(key, count);
    }
    return Parse::kDone;
  }

  Parse MoveBy(const std::string& key, std::size_t count) {
    Motion motion;
    const auto parsed = Move(key, cursor_, count, 0, motion);
    if (parsed == Parse::kDone) result_.cursor = text_.Clamp(motion.target);
    return parsed;
  }

  // What `g` starts, other than motions.
  static std::optional<CommandId> AfterG(char next) {
    if (next == 't') return CommandId::kNextTab;
    if (next == 'T') return CommandId::kPreviousTab;
    if (next == 'f' || next == 'd') return CommandId::kFollowLink;
    return std::nullopt;
  }

  void MeasureSelection() {
    const auto low = std::min(vim_.anchor_, vim_.cursor_);
    const auto high = std::max(vim_.anchor_, vim_.cursor_);
    shape_.linewise = vim_.mode_ == VimMode::kVisualLine;
    shape_.lines =
        1 + static_cast<std::size_t>(std::count(
                text_.bytes.begin() + static_cast<long>(low),
                text_.bytes.begin() + static_cast<long>(high), '\n'));
    if (shape_.linewise) return;
    const auto from = std::max(low, text_.LineStart(high));
    shape_.characters = text_.Column(high) - text_.Column(from) + 1;
  }

  Parse Visual() {
    cursor_ = vim_.cursor_;
    result_.cursor = cursor_;
    MeasureSelection();
    Count();
    if (ReadRegister() != Parse::kDone) return Parse::kIncomplete;
    Count();
    const auto count = count_;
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
        std::string content = Stored().text;
        clipboard_ = false;
        Yank(range);
        Enter(VimMode::kNormal);
        Edit(range.begin, range.end, std::move(content), range.begin);
        break;
      }
      case 'J':
        cursor_ = Selection().begin;
        Enter(VimMode::kNormal);
        result_.cursor = cursor_;
        Join(shape_.lines);
        break;
      case ':':
        vim_.prompt_ = ":'<,'>";
        break;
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
  // The command without its counts, which multiply.
  std::string keys_;
  std::size_t count_ = 0;
  Vim::Change shape_;
  bool clipboard_ = false;
  bool repeated_ = false;
  // State to go back to when the command names a register there is not.
  std::optional<Vim> refused_;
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
  if (!prompt_.empty()) return PromptKey(key, text, cursor);
  if (mode_ == VimMode::kInsert) {
    if (key != "<Esc>") return result;
    mode_ = VimMode::kNormal;
    RememberInserted(text);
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
  if (key == "<C-d>" || key == "<C-u>") {
    pending_ = std::to_string(std::max<std::size_t>(half_page_, 1));
    key = key == "<C-d>" ? "j" : "k";
  }
  if (key == "<Del>") key = "x";
  if (key == "<Left>" || key == "<BS>") key = "h";
  if (key == "<Right>") key = "l";
  if (key == "<Up>") key = "k";
  if (key == "<Down>" || key == "<CR>") key = "j";
  if (key.size() > 1 && key.front() == '<' && key.back() == '>') return result;
  pending_ += key;
  return VimCommand(*this, text, cursor).Run();
}

VimResult Vim::PromptKey(std::string_view key, std::string_view text,
                         std::size_t cursor) {
  VimCommand command(*this, text, cursor);
  if (key == "<Esc>") {
    prompt_.clear();
    pending_.clear();
    return command.Finish();
  }
  if (key == "<BS>") {
    prompt_.resize(Text{prompt_}.Prev(prompt_.size()));
    if (prompt_.empty()) pending_.clear();
    return command.Finish();
  }
  if (key != "<CR>") {
    const bool named = key.size() > 1 && key.front() == '<';
    if (!named) prompt_ += key;
    return command.Finish();
  }
  const std::string typed = std::exchange(prompt_, {});
  const auto rest = std::string_view(typed).substr(1);
  if (typed.front() == ':') {
    pending_.clear();
    return command.RunEx(rest);
  }
  if (!rest.empty()) search_.text = rest;
  if (!rest.empty()) search_.whole_word = false;
  search_.forward = typed.front() == '/';
  // The search is over; what waited for it goes on as if `n` was typed.
  pending_ += 'n';
  return command.Run();
}

void Vim::RememberInserted(std::string_view text) {
  const auto before = std::exchange(insert_text_, {});
  const std::string_view old = before;
  auto begin = insert_at_;
  auto tail = old.size() - begin;
  if (text.size() < old.size() || !text.starts_with(old.substr(0, begin)) ||
      !text.ends_with(old.substr(begin))) {
    // Typed elsewhere or erased more than was typed: keep what is new.
    const auto limit = std::min(old.size(), text.size());
    begin = tail = 0;
    while (begin < limit && old[begin] == text[begin]) ++begin;
    while (begin > 0 && begin < text.size() && Continuation(text[begin])) {
      --begin;
    }
    while (tail < limit - begin &&
           old[old.size() - 1 - tail] == text[text.size() - 1 - tail]) {
      ++tail;
    }
    while (tail > 0 && Continuation(text[text.size() - tail])) --tail;
  }
  change_.inserted = text.substr(begin, text.size() - tail - begin);
}

std::optional<TypedCommand> CommandTyped(std::string_view typed) {
  const auto trim = [](std::string_view text) {
    const auto first = text.find_first_not_of(' ');
    if (first == std::string_view::npos) return std::string_view();
    return text.substr(first, text.find_last_not_of(' ') - first + 1);
  };
  typed = trim(typed);
  const auto end = typed.find(' ');
  auto name = typed.substr(0, end);
  const auto argument =
      end == std::string_view::npos ? "" : trim(typed.substr(end));
  const bool forced = name.ends_with('!');
  if (forced) name.remove_suffix(1);
  const auto* const found = std::find_if(
      std::begin(kExNames), std::end(kExNames), [&](const ExName& known) {
        return known.name == name;
      });
  if (found == std::end(kExNames)) return std::nullopt;
  if (forced && (name.starts_with('q') || name == "e" || name == "edit")) {
    throw std::invalid_argument(
        Tr("Notes save themselves: u undoes, and :q closes"));
  }
  const bool takes =
      found->id == CommandId::kQuickOpen || found->id == CommandId::kNewNote;
  if (!argument.empty() && !takes) return std::nullopt;
  return TypedCommand{found->id, std::string(argument)};
}

VimResult Vim::Select(std::string_view text, std::size_t anchor,
                      std::size_t cursor) {
  Reset();
  mode_ = VimMode::kVisual;
  anchor_ = anchor;
  cursor_ = cursor;
  VimResult result;
  result.handled = true;
  result.cursor = cursor;
  result.selection_begin = std::min(anchor, cursor);
  result.selection_end = Text{text}.Next(std::max(anchor, cursor));
  return result;
}

void Vim::Reset() {
  mode_ = VimMode::kNormal;
  prompt_.clear();
  insert_text_.clear();
  insert_at_ = 0;
  pending_.clear();
  column_at_ = kNone;
}

}  // namespace mandua
