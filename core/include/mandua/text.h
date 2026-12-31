#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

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

/** @brief A part of a text, in bytes unless said otherwise. */
struct Span {
  /** @brief First position. */
  std::size_t begin = 0;
  /** @brief Position after the last. */
  std::size_t end = 0;

  /** @brief Compares two parts.
   * @param other Part to compare with.
   * @return True if they are the same.
   */
  bool operator==(const Span& other) const = default;
};

/** @brief A text reduced to what counts when looking for something. */
struct FoldedText {
  /** @brief Letters in lower case and without accents. */
  std::u32string letters;
  /** @brief Byte where each letter starts, and the size of the text. */
  std::vector<std::size_t> starts;
};

/** @brief Drops case and accents, for looking for something.
 * @param text UTF-8 text; bytes that are not are kept as they are.
 * @return Its letters and where they are.
 */
[[nodiscard]] FoldedText FoldLetters(std::string_view text);

/** @brief Splits what somebody looks for into words, without case or accents.
 * @param text UTF-8 text.
 * @return Whatever is between spaces.
 */
[[nodiscard]] std::vector<std::u32string> FoldWords(std::string_view text);

/** @brief Tells whether a word starts at a letter.
 * @param letters Text from FoldLetters.
 * @param at Place of the letter.
 * @return True if a letter or digit is there and none before it.
 */
[[nodiscard]] bool StartsWord(const std::u32string& letters, std::size_t at);

/** @brief Finds where a line begins.
 * @param text Any text.
 * @param line Number of the line, from 1.
 * @return Its first byte; that of the last line if there are fewer.
 */
[[nodiscard]] std::size_t StartOfLine(std::string_view text, std::size_t line);

/** @brief Finds where a cursor goes when something else changes the text.
 * @param before Text that it was in.
 * @param after Text that replaces it.
 * @param cursor Bytes before the cursor.
 * @return Bytes before it in the new text, beside the same letters if they are
 * still there.
 */
[[nodiscard]] std::size_t KeepPlace(std::string_view before,
                                    std::string_view after, std::size_t cursor);

/** @brief Counts characters, as a column of text does.
 * @param text UTF-8 text without anything wide or combined.
 * @return Number of characters.
 */
[[nodiscard]] std::size_t CountCharacters(std::string_view text);

/** @brief Measures a text in columns of a font where letters are equally wide.
 * @param text UTF-8 text.
 * @return Two for each wide letter, such as those of Chinese and most emojis,
 * none for marks over a letter, and one for the others.
 */
[[nodiscard]] std::size_t ColumnsOf(std::string_view text);

/** @brief Counts words, leaving out Markdown punctuation on its own.
 * @param text UTF-8 text.
 * @return Number of words.
 */
[[nodiscard]] std::size_t CountWords(std::string_view text);

}  // namespace mandua
