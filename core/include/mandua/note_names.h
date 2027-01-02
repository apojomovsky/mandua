#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/text.h"

namespace mandua {

/** @brief Names notes so that each can be told from the others.
 * @param ids Note identifiers that are seen together, of which some may be the
 * same.
 * @return The name of each without folders, followed by as much of the end of
 * its folder as it takes if another note has that name.
 */
[[nodiscard]] std::vector<std::string> NamesApart(
    const std::vector<std::string>& ids);

/** @brief Moves marks after the middle of their text was replaced.
 * @param marks Parts of the whole text, in order.
 * @param cut What was taken out of it.
 * @param length Length of what is there instead, which is in no mark.
 * @return The same parts in the shorter text, without those that were cut.
 */
[[nodiscard]] std::vector<Span> CutMarks(const std::vector<Span>& marks,
                                         Span cut, std::size_t length);

/** @brief A name for a note that nobody has named. */
struct TextName {
  /** @brief The name, without folders; empty if the text has no words. */
  std::string name;
  /** @brief Whether its line is finished, as there is another after it. */
  bool finished = false;
};

/** @brief Makes a name from the first line of a text that has words.
 *
 * It is one that every system takes for a file, and that a link can have. It
 * may be that of another note.
 * @param text Contents of a note.
 * @return The name, and whether more of it may still be typed.
 */
[[nodiscard]] TextName NameFromText(std::string_view text);

}  // namespace mandua
