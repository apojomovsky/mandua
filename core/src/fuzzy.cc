#include "mandua/fuzzy.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace mandua {
namespace {

// Longer ones are not names; this bounds the work for one.
constexpr std::size_t kLongest = 400;
constexpr std::size_t kLongestWord = 64;

// What a letter is worth, by where it is.
constexpr int kLetter = 1;
constexpr int kInName = 2;
constexpr int kStartsWord = 6;
constexpr int kFollows = 8;
constexpr int kGap = -2;
constexpr int kInOrder = 4;
// The score of what does not match.
constexpr int kNone = std::numeric_limits<int>::min() / 2;

struct Candidate {
  const std::u32string& letters;
  // Where the name starts, after the folders.
  std::size_t name;
};

struct WordMatch {
  int score = 0;
  std::vector<std::size_t> at;
};

int Worth(const Candidate& text, std::size_t at) {
  return kLetter + (at >= text.name ? kInName : 0) +
         (StartsWord(text.letters, at) ? kStartsWord : 0);
}

bool Contains(const std::u32string& text, const std::u32string& word) {
  std::size_t found = 0;
  for (std::size_t i = 0; i < text.size() && found < word.size(); ++i) {
    if (text[i] == word[found]) ++found;
  }
  return found == word.size();
}

// Letters scattered over a long name mean nothing.
bool Meant(const Candidate& text, const std::vector<std::size_t>& at) {
  if (at.back() - at.front() < 2 * at.size() + 2) return true;
  for (std::size_t i = 0; i < at.size(); ++i) {
    const bool follows = i > 0 && at[i] == at[i - 1] + 1;
    if (!follows && !StartsWord(text.letters, at[i])) return false;
  }
  return true;
}

// The best way to find the letters of a word in order, by dynamic programming:
// `best[i][j]` is for the first i + 1 letters with the last of them at j.
std::optional<WordMatch> MatchWord(const Candidate& text,
                                   const std::u32string& word) {
  if (!Contains(text.letters, word)) return std::nullopt;
  const std::size_t width = text.letters.size();
  std::vector<int> best(word.size() * width, kNone);
  std::vector<std::size_t> from(word.size() * width, 0);
  for (std::size_t i = 0; i < word.size(); ++i) {
    // The best place of the letter before, leaving a gap.
    int apart = kNone;
    std::size_t apart_at = 0;
    for (std::size_t j = i; j < width; ++j) {
      const std::size_t above = i == 0 ? 0 : (i - 1) * width;
      if (i > 0 && j >= 2 && best[above + j - 2] > apart) {
        apart = best[above + j - 2];
        apart_at = j - 2;
      }
      if (text.letters[j] != word[i]) continue;
      int before = 0;
      if (i > 0) {
        const int together = best[above + j - 1] + kFollows;
        const bool follows = together >= apart + kGap;
        before = follows ? together : apart + kGap;
        from[i * width + j] = follows ? j - 1 : apart_at;
      }
      if (before > kNone / 2) {
        best[i * width + j] = before + Worth(text, j);
      }
    }
  }
  const auto last = best.end() - static_cast<std::ptrdiff_t>(width);
  const auto top = std::max_element(last, best.end());
  WordMatch match{*top, std::vector<std::size_t>(word.size())};
  auto at = static_cast<std::size_t>(top - last);
  for (std::size_t i = word.size(); i-- > 0;) {
    match.at[i] = at;
    at = from[i * width + at];
  }
  if (!Meant(text, match.at)) return std::nullopt;
  return match;
}

}  // namespace

FuzzyQuery::FuzzyQuery(std::string_view query) : words_(FoldWords(query)) {
  for (auto& word : words_) word.resize(std::min(word.size(), kLongestWord));
}

std::optional<FuzzyMatch> FuzzyQuery::Match(std::string_view text) const {
  if (words_.empty()) return FuzzyMatch{};
  auto folded = FoldLetters(text);
  folded.letters.resize(std::min(folded.letters.size(), kLongest));
  const auto slash = folded.letters.rfind(U'/');
  const Candidate candidate{folded.letters,
                            slash == std::u32string::npos ? 0 : slash + 1};
  int score = 0;
  std::vector<std::size_t> letters;
  std::size_t previous = 0;
  bool in_order = words_.size() > 1;
  for (const auto& word : words_) {
    auto match = MatchWord(candidate, word);
    if (!match) return std::nullopt;
    score += match->score;
    in_order = in_order && match->at.front() >= previous;
    previous = match->at.back();
    letters.insert(letters.end(), match->at.begin(), match->at.end());
  }
  if (in_order) score += kInOrder;
  const std::size_t length =
      folded.letters.size() - candidate.name + candidate.name / 4;
  FuzzyMatch result{
      score * kFuzzyPoint -
          static_cast<int>(std::min<std::size_t>(length, kFuzzyPoint - 1)),
      {}};
  std::sort(letters.begin(), letters.end());
  letters.erase(std::unique(letters.begin(), letters.end()), letters.end());
  for (const auto at : letters) {
    const Span span{folded.starts[at], folded.starts[at + 1]};
    if (!result.marks.empty() && result.marks.back().end == span.begin) {
      result.marks.back().end = span.end;
    } else {
      result.marks.push_back(span);
    }
  }
  return result;
}

std::vector<std::string> FuzzyFilter(const std::vector<std::string>& texts,
                                     std::string_view query) {
  const FuzzyQuery wanted(query);
  if (wanted.Empty()) return texts;
  std::vector<std::pair<int, const std::string*>> scored;
  for (const auto& text : texts) {
    if (const auto match = wanted.Match(text)) {
      scored.emplace_back(match->score, &text);
    }
  }
  std::stable_sort(scored.begin(), scored.end(),
                   [](const auto& left, const auto& right) {
                     return left.first > right.first;
                   });
  std::vector<std::string> result;
  result.reserve(scored.size());
  for (const auto& entry : scored) result.push_back(*entry.second);
  return result;
}

}  // namespace mandua
