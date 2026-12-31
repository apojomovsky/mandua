#pragma once

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace mandua {

/** @brief Part of a text, for those that read and write tasks. */
struct Range {
  /** @brief Its first byte. */
  std::size_t begin;
  /** @brief The byte after its last one. */
  std::size_t end;
};

/** @brief Tells whether a byte is a blank of a line.
 * @param c The byte.
 * @return True for spaces, tabs and carriage returns.
 */
inline bool Blank(char c) {
  return c == ' ' || c == '\t' || c == '\r';
}

/** @brief Finds the line around a position.
 * @param source A text.
 * @param position Offset in it.
 * @return The line without its line end.
 */
inline Range LineAt(std::string_view source, std::size_t position) {
  const auto before =
      position == 0 ? std::string_view::npos : source.rfind('\n', position - 1);
  const auto begin = before == std::string_view::npos ? 0 : before + 1;
  auto end = std::min(source.find('\n', position), source.size());
  if (end > begin && source[end - 1] == '\r') --end;
  return {begin, end};
}

/** @brief Gets part of a text.
 * @param text The text.
 * @param range Which part.
 * @return It.
 */
inline std::string_view Part(std::string_view text, Range range) {
  return text.substr(range.begin, range.end - range.begin);
}

/** @brief Tells how far a line is indented.
 * @param line The line.
 * @return Columns.
 */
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

/** @brief Tells whether a line has nothing to read.
 * @param line The line.
 * @return True if all of it is blank.
 */
inline bool IsBlank(std::string_view line) {
  return std::all_of(line.begin(), line.end(), Blank);
}

}  // namespace mandua
