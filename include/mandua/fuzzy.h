#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/text.h"

namespace mandua {

/** @brief How well a text matches a query. */
struct FuzzyMatch {
  /** @brief Higher is better; only comparable for the same query. */
  int score = 0;
  /** @brief Matching letters, in order and without overlaps. */
  std::vector<Span> marks;
};

/** @brief What one letter more in the right place is worth in a score. */
inline constexpr int kFuzzyPoint = 256;

/** @brief Compares texts with a query typed in a hurry.
 *
 * Every word of the query must match, in any order, ignoring case and accents.
 */
class FuzzyQuery {
 public:
  /** @brief Prepares a query.
   * @param query Words separated by spaces.
   */
  explicit FuzzyQuery(std::string_view query);

  /** @brief Tells whether everything matches.
   * @return True if there are no words.
   */
  [[nodiscard]] bool Empty() const { return words_.empty(); }

  /** @brief Compares a text.
   * @param text Path or title; what follows the last `/` weighs more.
   * @return The match, or an empty optional if there is none.
   */
  [[nodiscard]] std::optional<FuzzyMatch> Match(std::string_view text) const;

 private:
  std::vector<std::u32string> words_;
};

/** @brief Ranks the texts matching a query.
 * @param texts Candidates.
 * @param query Words to find; see FuzzyQuery.
 * @return Matches, best first; all texts for an empty query.
 */
[[nodiscard]] std::vector<std::string> FuzzyFilter(
    const std::vector<std::string>& texts, std::string_view query);

}  // namespace mandua
