#include "terminal/frames.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <ostream>
#include <utility>

#include <ftxui/screen/string.hpp>

namespace mandua {
namespace {

constexpr char kEscape = '\x1b';
// Moving the cursor takes about as much as writing these cells again.
constexpr std::size_t kNear = 6;

// The style of what comes next, as told by the codes so far.
class Style {
 public:
  void Take(std::string_view code) {
    // Each kind of FTXUI has a code of its own, but for colours and for bold
    // and dim, which are taken away together.
    if (code.empty() || code == "0") {
      *this = {};
    } else if (code == "22") {
      on_[1] = on_[2] = false;
    } else if (code == "24") {
      on_[4] = twice_ = false;
    } else if (code == "21") {
      on_[4] = false;
      twice_ = true;
    } else if (code.size() == 1) {
      const auto which = static_cast<std::size_t>(code[0] - '0');
      on_[which] = true;
      if (which == 4) twice_ = false;
    } else if (code.size() == 2 && code[0] == '2') {
      on_[static_cast<std::size_t>(code[1] - '0')] = false;
    } else if (code == "39") {
      text_.clear();
    } else if (code == "49") {
      ground_.clear();
    } else if (code[0] == '4' || code.starts_with("10")) {
      ground_ = code;
    } else {
      text_ = code;
    }
  }

  [[nodiscard]] std::string Codes() const {
    std::string codes;
    const auto add = [&codes](std::string_view code) {
      if (!codes.empty()) codes += ';';
      codes += code;
    };
    for (std::size_t i = 1; i < on_.size(); ++i) {
      if (on_[i]) add(std::to_string(i));
    }
    if (twice_) add("21");
    if (!text_.empty()) add(text_);
    if (!ground_.empty()) add(ground_);
    return codes;
  }

 private:
  // By their codes, from 1 to 9.
  std::array<bool, 10> on_{};
  bool twice_ = false;
  std::string text_;
  std::string ground_;
};

struct Token {
  enum class Kind { kText, kControl, kCode, kLink, kOther };
  Kind kind = Kind::kText;
  std::string_view all;
  // Of a code, what goes before its letter; of a link, where it leads.
  std::string_view value;
};

Token TakeToken(std::string_view& rest) {
  const auto take = [&rest](Token::Kind kind, std::size_t size) {
    Token token{kind, rest.substr(0, size), {}};
    rest.remove_prefix(token.all.size());
    return token;
  };
  if (rest[0] != kEscape) {
    if (static_cast<unsigned char>(rest[0]) < 0x20) {
      return take(Token::Kind::kControl, 1);
    }
    std::size_t end = 1;
    while (end < rest.size() && static_cast<unsigned char>(rest[end]) >= 0x20) {
      ++end;
    }
    return take(Token::Kind::kText, end);
  }
  if (rest.size() > 1 && rest[1] == '[') {
    std::size_t end = 2;
    while (end < rest.size() && (rest[end] < '@' || rest[end] > '~')) ++end;
    Token token = take(Token::Kind::kCode, end + 1);
    token.value = token.all.substr(2, end - 2);
    return token;
  }
  if (rest.size() > 1 && (rest[1] == ']' || rest[1] == 'P')) {
    // These end with ESC \ or, some of them, with a bell.
    std::size_t end = 2;
    while (end < rest.size() && rest[end] != '\a' && rest[end] != kEscape) {
      ++end;
    }
    const bool bell = end < rest.size() && rest[end] == '\a';
    const bool link = rest.starts_with("\x1b]8;;");
    Token token = take(link ? Token::Kind::kLink : Token::Kind::kOther,
                       end + (bell ? 1 : 2));
    if (link) token.value = token.all.substr(5, end - 5);
    return token;
  }
  return take(Token::Kind::kOther, 2);
}

std::size_t Number(std::string_view text) {
  std::size_t number = 1;
  std::from_chars(text.data(), text.data() + text.size(), number);
  return number;
}

// Whether something that is not a frame leaves the screen as it was.
bool LeavesScreen(std::string_view written) {
  while (!written.empty()) {
    const Token token = TakeToken(written);
    const char last = token.all.back();
    const bool mode = token.kind == Token::Kind::kCode &&
                      token.value.starts_with('?') &&
                      (last == 'h' || last == 'l') && token.value != "?1049" &&
                      token.value != "?25";
    const bool copied = token.all.starts_with("\x1b]52;");
    if (!mode && !copied && token.all != std::string_view("\0", 1)) {
      return false;
    }
  }
  return true;
}

// Whether the place of each cell is sure: terminals do not agree on how wide
// some characters are.
bool Sure(std::string_view glyph) {
  if (glyph.empty()) return false;
  const auto first = static_cast<unsigned char>(glyph[0]);
  const std::size_t size = first < 0x80   ? 1
                           : first < 0xE0 ? 2
                           : first < 0xF0 ? 3
                                          : 4;
  // Pictures, and characters joined to others.
  return size < 4 && glyph.size() == size;
}

std::string GoTo(std::size_t row, std::size_t column) {
  return "\x1b[" + std::to_string(row + 1) + ";" + std::to_string(column + 1) +
         "H";
}

}  // namespace

Frames::Frame Frames::Read(std::string_view written) {
  Frame frame;
  Style style;
  std::string codes;
  std::string link;
  std::size_t y = 0;
  std::size_t x = 0;
  // After the last cell of a row the cursor stays on it.
  const auto settle = [&] {
    if (!frame.rows.empty()) x = std::min(x, frame.rows[0].size() - 1);
  };
  while (!written.empty()) {
    const Token token = TakeToken(written);
    const char last = token.all.back();
    switch (token.kind) {
      case Token::Kind::kText: {
        if (frame.rows.size() <= y) frame.rows.resize(y + 1);
        for (auto& glyph : ftxui::Utf8ToGlyphs(std::string(token.all))) {
          frame.rows[y].push_back({std::move(glyph), codes, link});
        }
        x = frame.rows[y].size();
        break;
      }
      case Token::Kind::kControl:
        if (last == '\n') ++y;
        if (last == '\r') x = 0;
        break;
      case Token::Kind::kLink:
        link = token.value;
        break;
      case Token::Kind::kCode:
        if (last == 'm') {
          style.Take(token.value);
          codes = style.Codes();
        } else if (last == 'K') {
          frame.clear = true;
        } else if (last == 'A' || last == 'B' || last == 'C' || last == 'D') {
          // Before the first cell they only go back to the corner.
          if (frame.rows.empty()) break;
          settle();
          const std::size_t steps = Number(token.value);
          if (last == 'A') y -= std::min(y, steps);
          if (last == 'B') y += steps;
          if (last == 'C') x += steps;
          if (last == 'D') x -= std::min(x, steps);
        } else if (token.value == "?25") {
          frame.cursor.shown = last == 'h';
        } else if (last == 'q' && token.value.ends_with(' ')) {
          frame.cursor.shape = token.all;
        } else {
          frame.other += token.all;
        }
        break;
      case Token::Kind::kOther:
        frame.other += token.all;
        break;
    }
  }
  settle();
  frame.cursor.row = y;
  frame.cursor.column = x;
  return frame;
}

// Leaves the style as it found it, which is the plain one.
void Frames::Write(const Row& row, std::size_t y, std::size_t begin,
                   std::size_t end, std::string& out) {
  out += GoTo(y, begin);
  std::string style;
  std::string link;
  for (std::size_t x = begin; x < end; ++x) {
    const Cell& cell = row[x];
    if (cell.link != link) {
      out += "\x1b]8;;" + cell.link + "\x1b\\";
      link = cell.link;
    }
    if (cell.style != style) {
      // An empty one is the plain style.
      out += "\x1b[";
      if (!style.empty() && !cell.style.empty()) out += "0;";
      out += cell.style + "m";
      style = cell.style;
    }
    out += cell.glyph;
  }
  if (!style.empty()) out += "\x1b[m";
  if (!link.empty()) out += "\x1b]8;;\x1b\\";
}

void Frames::WriteChanges(const Row& now, const Row& before, std::size_t y,
                          std::string& out) {
  if (now == before) return;
  const auto sure = [](const Row& row) {
    return std::all_of(row.begin(), row.end(), [](const Cell& cell) {
      return Sure(cell.glyph);
    });
  };
  if (now.size() != before.size() || !sure(now) || !sure(before)) {
    return Write(now, y, 0, now.size(), out);
  }
  for (std::size_t x = 0; x < now.size(); ++x) {
    if (now[x] == before[x]) continue;
    std::size_t end = x + 1;
    for (std::size_t i = end; i < now.size() && i < end + kNear; ++i) {
      if (now[i] != before[i]) end = i + 1;
    }
    Write(now, y, x, end, out);
    x = end;
  }
}

std::string Frames::Next(std::string_view written) {
  // Rows are only divided so in a frame.
  if (written.find("\r\n") == std::string_view::npos) {
    if (!LeavesScreen(written)) Forget();
    return std::string(written);
  }
  Frame frame = Read(written);
  const bool whole = frame.clear || rows_.size() != frame.rows.size();
  std::string cells;
  for (std::size_t y = 0; y < frame.rows.size(); ++y) {
    if (whole) {
      Write(frame.rows[y], y, 0, frame.rows[y].size(), cells);
    } else {
      WriteChanges(frame.rows[y], rows_[y], y, cells);
    }
  }
  std::string out = std::move(frame.other);
  if (whole || !cells.empty()) {
    // Terminals that know it show it all at once, and others ignore it.
    out += "\x1b[?2026h";
    if (whole) out += "\x1b[m\x1b[2J";
    out += cells;
  }
  if (whole || !cells.empty() || frame.cursor != cursor_) {
    out += GoTo(frame.cursor.row, frame.cursor.column);
  }
  if (whole || frame.cursor.shown != cursor_.shown) {
    out += frame.cursor.shown ? "\x1b[?25h" : "\x1b[?25l";
  }
  if (whole || frame.cursor.shape != cursor_.shape) out += frame.cursor.shape;
  if (whole || !cells.empty()) out += "\x1b[?2026l";
  rows_ = std::move(frame.rows);
  cursor_ = std::move(frame.cursor);
  return out;
}

void Frames::Forget() {
  rows_.clear();
  cursor_ = {};
}

FrameStream::FrameStream(std::ostream& stream)
    : stream_(stream), terminal_(stream.rdbuf()) {
  stream_.flush();
  stream_.rdbuf(this);
}

FrameStream::~FrameStream() {
  FrameStream::sync();
  stream_.rdbuf(terminal_);
}

FrameStream::int_type FrameStream::overflow(int_type letter) {
  if (!traits_type::eq_int_type(letter, traits_type::eof())) {
    written_ += traits_type::to_char_type(letter);
  }
  return traits_type::not_eof(letter);
}

std::streamsize FrameStream::xsputn(const char* text, std::streamsize size) {
  written_.append(text, static_cast<std::size_t>(size));
  return size;
}

int FrameStream::sync() {
  if (written_.empty()) return 0;
  const std::string out = frames_.Next(written_);
  written_.clear();
  const auto size = static_cast<std::streamsize>(out.size());
  if (size > 0 && terminal_->sputn(out.data(), size) != size) return -1;
  return terminal_->pubsync();
}

}  // namespace mandua
