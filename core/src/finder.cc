#include "mandua/finder.h"

#include <algorithm>
#include <cstdint>
#include <set>
#include <utility>

#include "mandua/fuzzy.h"
#include "mandua/recent_notes.h"
#include "mandua/search_index.h"

#include "excerpts.h"

namespace mandua {
namespace {

constexpr std::size_t kMostNames = 200;
constexpr std::size_t kMostTexts = 20;
// Shorter queries are in the text of nearly every note.
constexpr std::size_t kLeastLetters = 2;
// Wins over a similar match, not over a better one.
constexpr int kRecentBonus = 3 * kFuzzyPoint;

// Letters shown of a line before the first match in it.
constexpr std::size_t kLeadLetters = 24;

constexpr std::size_t kPreviewLines = 80;
constexpr std::size_t kPreviewBytes = 8192;
constexpr int kLinesBefore = 3;

void Describe(FoundNote& note, const std::string& body,
              const std::vector<std::u32string>& words) {
  const auto folded = FoldLetters(body);
  const auto best =
      FindBestLines(folded.letters, words, /*keep=*/1, /*all=*/false);
  if (best.lines.empty()) return;
  const auto& line = best.lines.front();
  note.at = folded.starts[line.marks.front().begin];
  note.line = Excerpt(body, folded, line, kLeadLetters);
}

}  // namespace

Finder::Finder(Workspace& workspace, std::string_view shown)
    : workspace_(workspace) {
  // Notes may have changed outside since the last time.
  workspace_.InvalidateIndex();
  auto all = workspace_.Notes();
  const std::set<std::string_view> existing(all.begin(), all.end());
  std::set<std::string> taken;
  for (auto& id : RecentNotes(workspace_.Root())) {
    if (id == shown || existing.count(id) == 0) continue;
    if (taken.insert(id).second) ids_.push_back(std::move(id));
  }
  recent_ = ids_.size();
  if (existing.count(shown) != 0) {
    taken.emplace(shown);
    ids_.emplace_back(shown);
  }
  for (auto& id : all) {
    if (taken.count(id) == 0) ids_.push_back(id);
  }
}

bool Finder::Exists(std::string_view id) const {
  return std::find(ids_.begin(), ids_.end(), id) != ids_.end();
}

std::vector<FoundNote> Finder::Find(std::string_view query) {
  more_texts_ = false;
  const FuzzyQuery wanted(query);
  struct Match {
    FuzzyMatch match;
    const std::string* id;
  };
  std::vector<Match> matches;
  for (std::size_t i = 0; i < ids_.size(); ++i) {
    if (wanted.Empty() && i >= kMostNames) break;
    auto match = wanted.Match(ids_[i]);
    if (!match) continue;
    if (i < recent_) match->score += kRecentBonus;
    matches.push_back({std::move(*match), &ids_[i]});
  }
  if (!wanted.Empty()) {
    std::stable_sort(matches.begin(), matches.end(),
                     [](const Match& left, const Match& right) {
                       return left.match.score > right.match.score;
                     });
  }
  std::vector<FoundNote> found;
  for (std::size_t i = 0; i < std::min(matches.size(), kMostNames); ++i) {
    found.push_back(NamedNote(*matches[i].id, matches[i].match.marks));
  }

  const auto words = FoldWords(query);
  if (std::none_of(words.begin(), words.end(), [](const auto& word) {
        return word.size() >= kLeastLetters;
      })) {
    return found;
  }
  std::set<std::string_view> named;
  for (const auto& match : matches) named.insert(*match.id);
  const auto skip = [&](const std::string& id) {
    return named.count(id) != 0;
  };
  // One more, to know whether these are all.
  auto texts = workspace_.FindText(query, kMostTexts + 1, skip);
  more_texts_ = texts.size() > kMostTexts;
  if (more_texts_) texts.pop_back();
  for (const auto& note : texts) {
    auto result = NamedNote(note.id, {});
    result.by_text = true;
    Describe(result, note.body, words);
    found.push_back(std::move(result));
  }
  return found;
}

std::string PreviewSource(std::string_view contents, std::size_t at) {
  at = std::min(at, contents.size());
  std::size_t begin = at == 0 ? 0 : contents.rfind('\n', at - 1) + 1;
  for (int i = 0; i < kLinesBefore && begin > 0; ++i) {
    begin = begin < 2 ? 0 : contents.rfind('\n', begin - 2) + 1;
  }
  // Code starting further up would be taken for text.
  bool code = false;
  for (std::size_t line = 0; line < begin;) {
    if (contents.substr(line).starts_with("```")) code = !code;
    const auto end = contents.find('\n', line);
    if (end == std::string_view::npos) break;
    line = end + 1;
  }
  std::size_t end = begin;
  for (std::size_t i = 0; i < kPreviewLines && end < contents.size(); ++i) {
    end = std::min(contents.find('\n', end), contents.size() - 1) + 1;
  }
  if (end - begin > kPreviewBytes) {
    end = begin + kPreviewBytes;
    while (end > begin &&
           (static_cast<std::uint8_t>(contents[end]) & 0xc0U) == 0x80U) {
      --end;
    }
  }
  return (code ? "```\n" : "") +
         std::string(contents.substr(begin, end - begin));
}

}  // namespace mandua
