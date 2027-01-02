#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/live_view.h"

namespace mandua::markdown {

/** @brief Formatting that can be applied to a note being edited. */
enum class Format : std::uint8_t {
  /** @brief Plain text, without heading or list marks. */
  kText,
  /** @brief Heading of level 1. */
  kTitle,
  /** @brief Heading of level 2. */
  kSubtitle,
  /** @brief Heading of level 3. */
  kSection,
  /** @brief Strong emphasis. */
  kBold,
  /** @brief Emphasis. */
  kItalic,
  /** @brief Bulleted list. */
  kBullets,
  /** @brief Numbered list. */
  kNumbers,
  /** @brief List of tasks. */
  kTasks,
  /** @brief Block quote. */
  kQuote,
  /** @brief Inline code, or a code block for several lines. */
  kCode,
  /** @brief Link. */
  kLink,
  /** @brief Items of a list, one level further in. */
  kIndent,
  /** @brief Items of a list, one level further out. */
  kOutdent,
};

/** @brief A replacement in a note. Positions are byte offsets. */
struct TextEdit {
  /** @brief Where the replaced text starts. */
  std::size_t begin = 0;
  /** @brief Just past the replaced text. */
  std::size_t end = 0;
  /** @brief What replaces it. */
  std::string text;
  /** @brief Start of the selection afterwards. */
  std::size_t selection_begin = 0;
  /** @brief End of the selection afterwards. */
  std::size_t selection_end = 0;
};

/** @brief Finds the change that turns a text into another one.
 * @param before The text.
 * @param after What it has to be.
 * @param cursor A place in it.
 * @return One change, as small as possible, and where that place is after it.
 */
[[nodiscard]] TextEdit EditBetween(std::string_view before,
                                   std::string_view after, std::size_t cursor);

/** @brief Applies formatting, or removes it if already there.
 * @param format What to apply.
 * @param source Note contents.
 * @param begin Start of the selection.
 * @param end End of the selection; `begin` if there is only a cursor.
 * @return Change to make, or an empty optional if there is none.
 */
[[nodiscard]] std::optional<TextEdit> ApplyFormat(Format format,
                                                  std::string_view source,
                                                  std::size_t begin,
                                                  std::size_t end);

/** @brief Works out what a new line does in a list or quote.
 * @param source Note contents.
 * @param cursor Where the line is broken.
 * @return Change that continues or ends it, or an empty optional for an
 * ordinary line break.
 */
[[nodiscard]] std::optional<TextEdit> ContinueLine(std::string_view source,
                                                   std::size_t cursor);

/** @brief Moves items of lists one level, with what is below each.
 * @param source Note contents.
 * @param begin Start of the selection.
 * @param end End of the selection; `begin` if there is only a cursor.
 * @param in Whether further in, below the item before; else further out.
 * @return Change to make, or an empty optional if there is none.
 */
[[nodiscard]] std::optional<TextEdit> MoveItems(std::string_view source,
                                                std::size_t begin,
                                                std::size_t end, bool in);

/** @brief Tells whether moving items is what a tab does somewhere.
 * @param source Note contents.
 * @param begin Start of the selection.
 * @param end End of the selection; `begin` if there is only a cursor.
 * @return Whether some item is there, even if it cannot move.
 */
[[nodiscard]] bool HasItems(std::string_view source, std::size_t begin,
                            std::size_t end);

/** @brief Works out what erasing backwards does where an item begins, before
 * its mark or after it.
 * @param source Note contents.
 * @param cursor Where to erase.
 * @return Change that takes its whole mark away, or an empty optional anywhere
 * else.
 */
[[nodiscard]] std::optional<TextEdit> EraseMark(std::string_view source,
                                                std::size_t cursor);

/** @brief Finds the text style of a line.
 * @param source Note contents.
 * @param position Any position in the line.
 * @return `kTitle`, `kSubtitle`, `kSection` or `kText`.
 */
[[nodiscard]] Format TextStyleAt(std::string_view source, std::size_t position);

/** @brief Finds the formats that are on, which applying them would remove.
 * @param source Note contents.
 * @param view Its live view.
 * @param begin Start of the selection.
 * @param end End of the selection; `begin` if there is only a cursor.
 * @return Those of lists, quote, bold, italic, code and link; not headings.
 */
[[nodiscard]] std::vector<Format> FormatsAt(std::string_view source,
                                            const LiveView& view,
                                            std::size_t begin, std::size_t end);

}  // namespace mandua::markdown
