#pragma once

#include <string_view>

namespace mandua {

/** @brief Checks for well-formed UTF-8.
 * @param text Bytes to check.
 * @return False on truncated, overlong, surrogate or out-of-range sequences.
 */
[[nodiscard]] bool IsValidUtf8(std::string_view text);

}  // namespace mandua
