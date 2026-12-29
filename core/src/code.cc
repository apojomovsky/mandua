#include "mandua/code.h"

#include <algorithm>
#include <array>
#include <string>

#include "mandua/text.h"

namespace mandua::markdown {
namespace {

constexpr auto kNone = std::string_view::npos;

// Lists of words have a blank on both sides of each one, to look for them
// whole.
constexpr std::string_view kShellWords =
    " alias break case cd continue declare do done echo elif else esac eval "
    "exec exit export fi for function if in local read readonly return select "
    "set shift source then time trap unset until while ";
constexpr std::string_view kCWords =
    " alignas alignof asm auto bool break case catch char char16_t char32_t "
    "char8_t class co_await co_return co_yield concept const const_cast "
    "consteval constexpr constinit continue decltype default delete do double "
    "dynamic_cast else enum explicit export extern final float for friend goto "
    "if inline int long mutable namespace new noexcept operator override "
    "private protected public register reinterpret_cast requires return short "
    "signed size_t sizeof static static_assert static_cast struct switch "
    "template this thread_local throw try typedef typeid typename union "
    "unsigned using virtual void volatile wchar_t while ";
constexpr std::string_view kPythonWords =
    " and as assert async await break case class continue def del elif else "
    "except finally for from global if import in is lambda match nonlocal not "
    "or pass raise return try while with yield ";
#define MANDUA_SCRIPT_WORDS                                                   \
  " as async await break case catch class const continue debugger default "   \
  "delete do else export extends finally for from function get if import in " \
  "instanceof let new of return set static super switch this throw try "      \
  "typeof var void while with yield "
constexpr std::string_view kScriptWords = MANDUA_SCRIPT_WORDS;
constexpr std::string_view kTypeScriptWords = MANDUA_SCRIPT_WORDS
    "abstract any asserts bigint boolean declare enum implements infer "
    "interface is keyof module namespace never number object override private "
    "protected public readonly satisfies string symbol type unknown ";
#undef MANDUA_SCRIPT_WORDS
constexpr std::string_view kSqlWords =
    " add all alter and any as asc autoincrement begin between bigint blob "
    "boolean by cascade case cast char check collate column commit constraint "
    "create cross current_date current_time current_timestamp database date "
    "decimal default delete desc distinct double drop else end escape except "
    "exists explain float foreign from full function glob grant group having "
    "if in index inner insert int integer intersect interval into is join key "
    "left like limit natural not numeric offset on or order outer over "
    "partition pragma primary procedure real recursive references rename "
    "replace returning revoke right rollback rows select serial set smallint "
    "table temporary text then time timestamp to transaction trigger truncate "
    "union unique update using vacuum values varchar view virtual when where "
    "window with without ";
constexpr std::string_view kRustWords =
    " as async await bool break char const continue crate dyn else enum extern "
    "f32 f64 fn for i128 i16 i32 i64 i8 if impl in isize let loop match mod "
    "move mut pub ref return self Self static str struct super trait type u128 "
    "u16 u32 u64 u8 union unsafe use usize where while ";

// How a language is read.
enum class Reading : std::uint8_t { kProgram, kYaml, kPage };

struct Grammar {
  std::string_view names;
  Reading reading = Reading::kProgram;
  std::string_view words = {};
  std::string_view constants = {};
  // What begins a comment that goes until the end of the line.
  std::string_view line_comment = {};
  // Whether it can have those of C, between /* and */.
  bool block_comments = false;
  // What strings are between, and which of those can have several lines.
  std::string_view quotes = {};
  std::string_view long_quotes = {};
  // Those where a backslash is one more letter.
  std::string_view raw_quotes = {};
  // What words can have besides letters, digits and low lines.
  std::string_view in_words = {};
  bool fold = false;
  // Particular to one or two of them.
  bool preprocessor = false;
  bool decorators = false;
  bool triple_quotes = false;
  bool lifetimes = false;
  bool keys = false;
  bool properties = false;
};

constexpr std::array kGrammars = {
    Grammar{.names = " bash sh shell zsh console ",
            .words = kShellWords,
            .constants = " true false ",
            .line_comment = "#",
            .quotes = "'\"",
            .long_quotes = "'\"",
            .raw_quotes = "'",
            .in_words = "-"},
    Grammar{.names = " c h cpp c++ cc cxx hpp ",
            .words = kCWords,
            .constants = " true false nullptr NULL ",
            .line_comment = "//",
            .block_comments = true,
            .quotes = "'\"",
            .preprocessor = true},
    Grammar{.names = " python py python3 ",
            .words = kPythonWords,
            .constants = " True False None ",
            .line_comment = "#",
            .quotes = "'\"",
            .decorators = true,
            .triple_quotes = true},
    Grammar{.names = " javascript js jsx mjs ",
            .words = kScriptWords,
            .constants = " true false null undefined NaN Infinity ",
            .line_comment = "//",
            .block_comments = true,
            .quotes = "'\"`",
            .long_quotes = "`",
            .in_words = "$"},
    Grammar{.names = " typescript ts tsx ",
            .words = kTypeScriptWords,
            .constants = " true false null undefined NaN Infinity ",
            .line_comment = "//",
            .block_comments = true,
            .quotes = "'\"`",
            .long_quotes = "`",
            .in_words = "$",
            .decorators = true},
    Grammar{.names = " json jsonc json5 ",
            .constants = " true false null ",
            .line_comment = "//",
            .block_comments = true,
            .quotes = "'\"",
            .keys = true},
    Grammar{.names = " yaml yml ",
            .reading = Reading::kYaml,
            .constants = " true false null yes no on off ~ "},
    Grammar{.names = " html xml svg ", .reading = Reading::kPage},
    Grammar{.names = " css scss ",
            .block_comments = true,
            .quotes = "'\"",
            .in_words = "-",
            .properties = true},
    Grammar{.names = " sql sqlite postgresql mysql ",
            .words = kSqlWords,
            .constants = " true false null ",
            .line_comment = "--",
            .block_comments = true,
            .quotes = "'\"",
            .long_quotes = "'",
            .raw_quotes = "'\"",
            .fold = true},
    Grammar{.names = " rust rs ",
            .words = kRustWords,
            .constants = " true false None ",
            .line_comment = "//",
            .block_comments = true,
            .quotes = "\"",
            .long_quotes = "\"",
            .lifetimes = true},
};

bool IsDigit(char c) {
  return c >= '0' && c <= '9';
}

bool IsBlank(char c) {
  return c == ' ' || c == '\t';
}

// A letter of a word. Those beyond ASCII take several bytes, all of them so.
bool IsLetter(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' ||
         static_cast<unsigned char>(c) >= 0x80;
}

bool Has(std::string_view letters, char c) {
  return letters.find(c) != kNone;
}

// Whether a list as those above has a word.
bool Lists(std::string_view list, std::string_view word) {
  if (word.empty() || word.find(' ') != kNone) return false;
  for (auto at = list.find(word); at != kNone; at = list.find(word, at + 1)) {
    if (list[at - 1] == ' ' && list[at + word.size()] == ' ') return true;
  }
  return false;
}

class Scanner {
 public:
  Scanner(const Grammar& grammar, std::string_view code)
      : grammar_(grammar), code_(code) {}

  std::vector<InkRun> Run() {
    while (at_ < code_.size()) {
      switch (grammar_.reading) {
        case Reading::kProgram:
          Program();
          break;
        case Reading::kYaml:
          YamlLine();
          break;
        case Reading::kPage:
          Page();
          break;
      }
    }
    return std::move(runs_);
  }

 private:
  [[nodiscard]] char Peek(std::size_t at) const {
    return at < code_.size() ? code_[at] : '\n';
  }

  [[nodiscard]] bool Next(std::string_view text) const {
    return !text.empty() && code_.substr(at_).starts_with(text);
  }

  [[nodiscard]] std::size_t LineEnd(std::size_t from) const {
    return std::min(code_.find('\n', from), code_.size());
  }

  [[nodiscard]] std::size_t AfterBlanks(std::size_t from) const {
    while (from < code_.size() && IsBlank(code_[from])) ++from;
    return from;
  }

  // Whether only blanks are before in the line.
  [[nodiscard]] bool StartsLine() const {
    auto before = at_;
    while (before > 0 && IsBlank(code_[before - 1])) --before;
    return before == 0 || code_[before - 1] == '\n';
  }

  [[nodiscard]] bool InWord(char c) const {
    return IsLetter(c) || IsDigit(c) || Has(grammar_.in_words, c);
  }

  [[nodiscard]] std::size_t WordEnd(std::size_t from) const {
    while (from < code_.size() && InWord(code_[from])) ++from;
    return from;
  }

  // Goes until a place, which is not plain.
  void Paint(std::size_t end, Ink ink) {
    if (!runs_.empty() && runs_.back().end == at_ && runs_.back().ink == ink) {
      runs_.back().end = end;
    } else if (end > at_) {
      runs_.push_back({at_, end, ink});
    }
    at_ = end;
  }

  // Where a string ends, just past its quotes.
  std::size_t StringEnd(std::string_view quote, bool several_lines, bool raw) {
    const std::size_t line = LineEnd(at_);
    auto& unclosed = unclosed_[quote.size() > 1 ? 1 : 0]
                              [quote == "\"" || quote == "\"\"\"" ? 0
                               : quote.front() == '\''            ? 1
                                                                  : 2];
    // Looking only once for an end that is not there keeps this fast.
    const std::size_t limit = several_lines && !unclosed ? code_.size() : line;
    for (auto i = at_ + quote.size(); i < limit; ++i) {
      if (code_[i] == '\\' && !raw) {
        ++i;
      } else if (code_.substr(i).starts_with(quote)) {
        return i + quote.size();
      }
    }
    if (several_lines) unclosed = true;
    return line;
  }

  bool Comment() {
    if (grammar_.block_comments && Next("/*")) {
      const auto end = code_.find("*/", at_ + 2);
      Paint(end == kNone ? code_.size() : end + 2, Ink::kComment);
      return true;
    }
    if (!Next(grammar_.line_comment)) return false;
    // In a shell it has to begin a word.
    if (grammar_.in_words == "-" && at_ > 0 &&
        !Has(" \t\n;()&|", code_[at_ - 1])) {
      return false;
    }
    Paint(LineEnd(at_), Ink::kComment);
    return true;
  }

  bool String() {
    const char quote = code_[at_];
    if (grammar_.lifetimes && quote == '\'') {
      // Either a letter or, without an end, how long something lives.
      std::size_t end = at_ + 2;
      if (Peek(at_ + 1) == '\\') {
        end = std::min(code_.find('\'', at_ + 3), LineEnd(at_));
      } else {
        while (end < code_.size() &&
               (static_cast<unsigned char>(code_[end]) & 0xc0U) == 0x80) {
          ++end;
        }
      }
      if (Peek(end) != '\'') return false;
      Paint(end + 1, Ink::kString);
      return true;
    }
    if (!Has(grammar_.quotes, quote)) return false;
    const auto one = code_.substr(at_, 1);
    const bool triple = grammar_.triple_quotes && Peek(at_ + 1) == quote &&
                        Peek(at_ + 2) == quote;
    const auto end = triple ? StringEnd(code_.substr(at_, 3), true, false)
                            : StringEnd(one, Has(grammar_.long_quotes, quote),
                                        Has(grammar_.raw_quotes, quote));
    const bool key = grammar_.keys && Peek(AfterBlanks(end)) == ':';
    Paint(end, key ? Ink::kKeyword : Ink::kString);
    return true;
  }

  // Where a number ends, with its unit or suffix.
  [[nodiscard]] std::size_t NumberEnd(std::size_t from) const {
    const bool hexadecimal =
        code_[from] == '0' && (Peek(from + 1) | 0x20) == 'x';
    auto end = from;
    while (end < code_.size()) {
      const char c = code_[end];
      const char next = Peek(end + 1);
      const bool sign = !hexadecimal && end > from && (c == '-' || c == '+') &&
                        (code_[end - 1] | 0x20) == 'e' && IsDigit(next);
      const bool point = c == '.' && IsDigit(next);
      const bool apart = grammar_.preprocessor && c == '\'' &&
                         (IsDigit(next) || IsLetter(next));
      if (!IsDigit(c) && !IsLetter(c) && !sign && !point && !apart) break;
      ++end;
    }
    return end;
  }

  void Word() {
    const auto end = WordEnd(at_);
    const auto word = code_.substr(at_, end - at_);
    if (grammar_.properties && IsProperty(end)) {
      value_ = true;
      return Paint(end, Ink::kKeyword);
    }
    const auto found = [&](std::string_view list) {
      return Lists(list, grammar_.fold ? FoldCase(word) : std::string(word));
    };
    if (found(grammar_.words)) return Paint(end, Ink::kKeyword);
    if (found(grammar_.constants)) return Paint(end, Ink::kNumber);
    at_ = end;
  }

  // In CSS, `a:` begins a value or belongs to a selector, as in `a:hover {`.
  bool IsProperty(std::size_t end) {
    if (value_ || Peek(AfterBlanks(end)) != ':') return false;
    if (stop_ < end)
      stop_ = std::min(code_.find_first_of(";{}", end), code_.size());
    return Peek(stop_) != '{';
  }

  // `#include <map>` and alike.
  bool Preprocessor() {
    if (!grammar_.preprocessor || code_[at_] != '#' || !StartsLine()) {
      return false;
    }
    const auto begin = AfterBlanks(at_ + 1);
    const auto end = WordEnd(begin);
    const bool include = code_.substr(begin, end - begin) == "include";
    Paint(end, Ink::kKeyword);
    const auto file = AfterBlanks(end);
    if (include && Peek(file) == '<') {
      const auto close = code_.find('>', file);
      at_ = file;
      Paint(close < LineEnd(file) ? close + 1 : LineEnd(file), Ink::kString);
    }
    return true;
  }

  void Program() {
    const char c = code_[at_];
    if (Comment() || String() || Preprocessor()) return;
    if (c == '@' && IsLetter(Peek(at_ + 1)) &&
        (grammar_.properties || (grammar_.decorators && StartsLine()))) {
      auto end = WordEnd(at_ + 1);
      while (Peek(end) == '.' && IsLetter(Peek(end + 1))) {
        end = WordEnd(end + 1);
      }
      return Paint(end, Ink::kKeyword);
    }
    if (grammar_.properties) {
      if (c == ';' || c == '{' || c == '}') value_ = false;
      if (c == '#' && value_) return Paint(WordEnd(at_ + 1), Ink::kNumber);
    }
    if (IsDigit(c) || (grammar_.keys && c == '-' && IsDigit(Peek(at_ + 1)))) {
      return Paint(NumberEnd(IsDigit(c) ? at_ : at_ + 1), Ink::kNumber);
    }
    if (IsLetter(c) || Has(grammar_.in_words, c)) return Word();
    ++at_;
  }

  void YamlLine() {
    const auto line = LineEnd(at_);
    at_ = AfterBlanks(at_);
    while (Peek(at_) == '-' && IsBlank(Peek(at_ + 1))) {
      at_ = AfterBlanks(at_ + 1);
    }
    if (at_ < line && !Has("#'\"[]{},&*!|>%@`", code_[at_])) {
      for (auto i = at_; i < line; ++i) {
        // A comment goes after a blank.
        if (code_[i] == '#' && IsBlank(code_[i - 1])) break;
        if (code_[i] != ':' || !(i + 1 >= line || IsBlank(code_[i + 1]))) {
          continue;
        }
        Paint(i, Ink::kKeyword);
        ++at_;
        break;
      }
    }
    while (at_ < line) YamlValue(line);
    // A string may have gone further.
    if (at_ == line) ++at_;
    at_ = std::min(at_, code_.size());
  }

  void YamlValue(std::size_t line) {
    const char c = code_[at_];
    if (IsBlank(c) || Has("[]{},", c)) {
      ++at_;
      return;
    }
    if (c == '#') return Paint(line, Ink::kComment);
    if (c == '"' || c == '\'') {
      return Paint(StringEnd(code_.substr(at_, 1), true, c == '\''),
                   Ink::kString);
    }
    const auto end = std::min(code_.find_first_of(" \t,]}", at_), line);
    const auto word = code_.substr(at_, end - at_);
    const auto digits = at_ + (c == '-' || c == '+' ? 1 : 0);
    const bool number = IsDigit(Peek(digits)) && NumberEnd(digits) == end;
    if (number || Lists(grammar_.constants, word)) {
      return Paint(end, Ink::kNumber);
    }
    // The rest of a text without quotes has no strings: it may be "it's".
    at_ = end;
    while (at_ < line && !Has(",]}", code_[at_]) &&
           !(code_[at_] == '#' && IsBlank(code_[at_ - 1]))) {
      ++at_;
    }
  }

  void Page() {
    if (inside_) return Tag();
    at_ = std::min(code_.find('<', at_), code_.size());
    if (at_ == code_.size()) return;
    if (Next("<!--")) {
      const auto end = code_.find("-->", at_ + 4);
      return Paint(end == kNone ? code_.size() : end + 3, Ink::kComment);
    }
    auto name = at_ + 1;
    if (Has("/!?", Peek(name))) ++name;
    if (!IsLetter(Peek(name))) {
      ++at_;
      return;
    }
    while (InWord(Peek(name)) || Has("-:.", Peek(name))) ++name;
    Paint(name, Ink::kKeyword);
    inside_ = true;
  }

  // What follows the name of a tag.
  void Tag() {
    const char c = code_[at_];
    const bool ends = Next("/>") || Next("?>");
    if (c == '>' || ends) {
      inside_ = false;
      return Paint(at_ + (ends ? 2 : 1), Ink::kKeyword);
    }
    if (c == '<') {
      inside_ = false;
      return;
    }
    if (c == '"' || c == '\'') {
      return Paint(StringEnd(code_.substr(at_, 1), true, true), Ink::kString);
    }
    ++at_;
  }

  const Grammar& grammar_;
  std::string_view code_;
  std::size_t at_ = 0;
  std::vector<InkRun> runs_;
  // Whether there is no end for a string that can have several lines, by how
  // many quotes it has and which.
  std::array<std::array<bool, 3>, 2> unclosed_{};
  // Of CSS: whether it is in a value, and where the next of `;{}` is.
  bool value_ = false;
  std::size_t stop_ = 0;
  // Whether it is inside of a tag.
  bool inside_ = false;
};

}  // namespace

std::vector<InkRun> ColourCode(std::string_view language,
                               std::string_view code) {
  const std::string name = FoldCase(language);
  const auto* const grammar = std::find_if(kGrammars.begin(), kGrammars.end(),
                                           [&](const Grammar& each) {
                                             return Lists(each.names, name);
                                           });
  if (grammar == kGrammars.end()) return {};
  return Scanner(*grammar, code).Run();
}

}  // namespace mandua::markdown
