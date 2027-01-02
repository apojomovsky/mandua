#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/finder.h"
#include "mandua/text.h"

namespace mandua {

/** @brief A line of a text with words that somebody looks for. */
struct WordsLine {
  /** @brief Place of its first letter. */
  std::size_t begin = 0;
  /** @brief Place after its last letter. */
  std::size_t end = 0;
  /** @brief Letters that match, in order. */
  std::vector<Span> marks;
};

/** @brief The lines of a text with the most words. */
struct BestLines {
  /** @brief The first of them. */
  std::vector<WordsLine> lines;
  /** @brief How many there are. */
  std::size_t count = 0;
};

/** @brief Finds the lines with the most of some words, at the start of words.
 * @param text Letters from FoldLetters.
 * @param words Words from FoldWords.
 * @param keep Most lines to return.
 * @param all Whether to count all, instead of stopping at the first line with
 *   every word.
 * @return The lines, in order; none if no word is there. */
[[nodiscard]] BestLines FindBestLines(const std::u32string& text,
                                      const std::vector<std::u32string>& words,
                                      std::size_t keep, bool all);

/** @brief Cuts the piece of a line to show, with its first match in sight.
 * @param body The whole text.
 * @param folded The same from FoldLetters.
 * @param line A line of it with some mark.
 * @param lead Letters to leave before the first match, if there are more than
 *   twice as many.
 * @return The piece and what matches in it. */
[[nodiscard]] MarkedText Excerpt(std::string_view body,
                                 const FoldedText& folded,
                                 const WordsLine& line, std::size_t lead);

/** @brief Takes a path apart.
 * @param id Note identifier.
 * @param marks What matches in it, in order.
 * @return The name and the folder of the note, with what matches. */
[[nodiscard]] FoundNote NamedNote(const std::string& id,
                                  const std::vector<Span>& marks);

}  // namespace mandua
