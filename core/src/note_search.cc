#include "mandua/note_search.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "mandua/language.h"
#include "mandua/text.h"

#include "excerpts.h"

namespace mandua {
namespace {

// Reading more takes longer than a key may, and nobody goes through so many.
constexpr std::size_t kNotesWithLines = 100;
constexpr std::size_t kLinesOfNote = 3;
// Letters before the first match, as the list is narrow.
constexpr std::size_t kLeadLetters = 8;

bool IsPartOfWord(char32_t letter) {
  return StartsWord(std::u32string(1, letter), 0);
}

// Without the punctuation around them, which the index leaves out.
std::vector<std::u32string> WordsOf(std::string_view query) {
  auto words = FoldWords(query);
  for (auto& word : words) {
    const auto first = std::find_if(word.begin(), word.end(), IsPartOfWord);
    const auto last = std::find_if(word.rbegin(), word.rend(), IsPartOfWord);
    word = first == word.end() ? std::u32string()
                               : std::u32string(first, last.base());
  }
  std::erase_if(words, [](const auto& word) {
    return word.empty();
  });
  return words;
}

// Where the words are in a path, which matches anywhere.
std::vector<Span> MarksIn(const std::string& id,
                          const std::vector<std::u32string>& words) {
  const auto folded = FoldLetters(id);
  std::vector<Span> marks;
  for (const auto& word : words) {
    for (auto at = folded.letters.find(word); at != std::u32string::npos;
         at = folded.letters.find(word, at + word.size())) {
      marks.push_back({folded.starts[at], folded.starts[at + word.size()]});
    }
  }
  std::sort(marks.begin(), marks.end(), [](const Span& one, const Span& other) {
    return one.begin < other.begin;
  });
  std::vector<Span> joined;
  for (const auto& mark : marks) {
    if (!joined.empty() && mark.begin <= joined.back().end) {
      joined.back().end = std::max(joined.back().end, mark.end);
    } else {
      joined.push_back(mark);
    }
  }
  return joined;
}

// The rows below the name of a note.
std::vector<SearchRow> LinesOf(const std::string& id, const std::string& body,
                               const std::vector<std::u32string>& words) {
  const auto folded = FoldLetters(body);
  // The first of those left out, which their row leads to, is needed too.
  const auto best = FindBestLines(folded.letters, words, kLinesOfNote + 1,
                                  /*all=*/true);
  std::vector<SearchRow> rows;
  for (const auto& line : best.lines) {
    SearchRow row;
    row.id = id;
    row.line = rows.size() + 1;
    row.at = folded.starts[line.marks.front().begin];
    if (rows.size() == kLinesOfNote) {
      row.text.text =
          Trn(best.count - kLinesOfNote, "{0} more line", "{0} more lines");
    } else {
      row.text = Excerpt(body, folded, line, kLeadLetters);
      std::replace(row.text.text.begin(), row.text.text.end(), '\t', ' ');
    }
    rows.push_back(std::move(row));
  }
  return rows;
}

}  // namespace

std::vector<SearchRow> SearchRows(Workspace& workspace, std::string_view query,
                                  const std::vector<std::string>& ids) {
  const auto words = WordsOf(query);
  const auto count = std::min(ids.size(), kNotesWithLines);
  const std::vector<std::string> first(
      ids.begin(), ids.begin() + static_cast<std::ptrdiff_t>(count));
  std::vector<std::vector<SearchRow>> lines(count);
  workspace.ReadIndexed(first, [&](std::size_t i, const std::string& body) {
    lines[i] = LinesOf(first[i], body, words);
  });
  std::vector<SearchRow> rows;
  for (std::size_t i = 0; i < ids.size(); ++i) {
    auto named = NamedNote(ids[i], MarksIn(ids[i], words));
    SearchRow name;
    name.id = ids[i];
    name.text = std::move(named.name);
    name.folder = std::move(named.folder.text);
    if (i < count && !lines[i].empty()) name.at = lines[i].front().at;
    rows.push_back(std::move(name));
    if (i < count) std::ranges::move(lines[i], std::back_inserter(rows));
  }
  return rows;
}

std::optional<std::size_t> PlaceFound(Workspace& workspace,
                                      std::string_view query,
                                      const std::string& id) {
  std::optional<std::size_t> place;
  workspace.ReadIndexed({id}, [&](std::size_t, const std::string& body) {
    const auto lines = LinesOf(id, body, WordsOf(query));
    if (!lines.empty()) place = lines.front().at;
  });
  return place;
}

}  // namespace mandua
