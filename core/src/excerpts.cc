#include "excerpts.h"

#include <algorithm>
#include <set>
#include <utility>

namespace mandua {
namespace {

// Letters shown of a line.
constexpr std::size_t kLineLetters = 160;

}  // namespace

BestLines FindBestLines(const std::u32string& text,
                        const std::vector<std::u32string>& words,
                        std::size_t keep, bool all) {
  BestLines best;
  std::size_t most = 0;
  for (std::size_t begin = 0;
       begin < text.size() && (all || most < words.size());) {
    const auto end = std::min(text.find(U'\n', begin), text.size());
    std::vector<Span> marks;
    std::set<std::size_t> found;
    for (std::size_t at = begin; at < end; ++at) {
      if (!StartsWord(text, at)) continue;
      for (std::size_t i = 0; i < words.size(); ++i) {
        if (text.compare(at, words[i].size(), words[i]) != 0) continue;
        found.insert(i);
        if (marks.empty() || marks.back().end <= at) {
          marks.push_back({at, at + words[i].size()});
        }
      }
    }
    if (found.size() > most) {
      most = found.size();
      best = {};
    }
    if (most > 0 && found.size() == most && ++best.count <= keep) {
      // Without the rest of a line end of Windows.
      const bool cut = end > begin && text[end - 1] == U'\r';
      best.lines.push_back({begin, cut ? end - 1 : end, std::move(marks)});
    }
    begin = end + 1;
  }
  return best;
}

MarkedText Excerpt(std::string_view body, const FoldedText& folded,
                   const WordsLine& line, std::size_t lead) {
  MarkedText piece;
  const std::size_t first = line.marks.front().begin;
  std::size_t begin = line.begin;
  while (begin < first && folded.letters[begin] <= U' ') ++begin;
  if (first > begin + 2 * lead) {
    begin = first - lead;
    while (begin < first && !StartsWord(folded.letters, begin)) ++begin;
    piece.text = "…";
  }
  const std::size_t end = std::min(line.end, begin + kLineLetters);
  const std::size_t shift = piece.text.size();
  const std::size_t from = folded.starts[begin];
  piece.text += body.substr(from, folded.starts[end] - from);
  for (const auto& mark : line.marks) {
    if (mark.end > end) break;
    piece.marks.push_back({folded.starts[mark.begin] - from + shift,
                           folded.starts[mark.end] - from + shift});
  }
  return piece;
}

FoundNote NamedNote(const std::string& id, const std::vector<Span>& marks) {
  FoundNote note;
  note.id = id;
  const auto slash = id.find_last_of('/');
  const std::size_t name = slash == std::string::npos ? 0 : slash + 1;
  note.name.text = id.substr(name);
  if (name > 0) note.folder.text = id.substr(0, slash);
  for (const auto& mark : marks) {
    // One can reach over the slash.
    if (mark.end > name) {
      note.name.marks.push_back(
          {std::max(mark.begin, name) - name, mark.end - name});
    }
    if (mark.begin < note.folder.text.size()) {
      note.folder.marks.push_back(
          {mark.begin, std::min(mark.end, note.folder.text.size())});
    }
  }
  return note;
}

}  // namespace mandua
