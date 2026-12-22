#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace mandua {

/** @brief Combines two sets of line edits made to the same text.
 *
 * Edits merge when they replace different lines; identical edits apply once.
 * @param base Text both sides started from.
 * @param ours One edited version.
 * @param theirs Other edited version.
 * @return Merged text, or an empty optional if the edits overlap.
 */
[[nodiscard]] std::optional<std::string> MergeLines(std::string_view base,
                                                    std::string_view ours,
                                                    std::string_view theirs);

}  // namespace mandua
