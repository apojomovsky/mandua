#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace mandua {

/** @brief Checks for well-formed UTF-8.
 * @param text Bytes to check.
 * @return False on truncated, overlong, surrogate or out-of-range sequences.
 */
[[nodiscard]] bool IsValidUtf8(std::string_view text);

/** @brief Lowers ASCII and accented Latin-1 letters for comparing.
 * @param text UTF-8 text.
 * @return Text of the same size, so that offsets in it stay valid.
 */
[[nodiscard]] std::string FoldCase(std::string_view text);

/** @brief Counts words, leaving out Markdown punctuation on its own.
 * @param text UTF-8 text.
 * @return Number of words.
 */
[[nodiscard]] std::size_t CountWords(std::string_view text);

}  // namespace mandua
