#pragma once

// Lines of a note, for those that read and write tasks.

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace mandua {

inline bool Blank(char c) {
  return c == ' ' || c == '\t' || c == '\r';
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

inline std::string_view Part(std::string_view text, Range range) {
  return text.substr(range.begin, range.end - range.begin);
}

// How far a line is indented, in columns.
inline std::size_t Indent(std::string_view line) {
  std::size_t columns = 0;
  for (const char c : line) {
    if (c == '\t') {
      columns += 4 - columns % 4;
    } else if (c == ' ') {
      ++columns;
    } else {
      break;
    }
  }
  return columns;
}

inline bool IsBlank(std::string_view line) {
  return std::all_of(line.begin(), line.end(), Blank);
}

}  // namespace mandua
