#include "mandua/note_tree.h"

#include <algorithm>
#include <optional>
#include <utility>

namespace mandua {
namespace {

char Lower(char c) {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

// Where the query appears verbatim, or the start of the text when it does not.
std::size_t Anchor(std::string_view id, std::string_view query) {
  const auto found = std::search(id.begin(), id.end(), query.begin(),
                                 query.end(), [](char left, char right) {
                                   return Lower(left) == Lower(right);
                                 });
  return found == id.end() ? 0 : static_cast<std::size_t>(found - id.begin());
}

// Higher is better: consecutive characters, word starts and filename hits win.
std::optional<int> Score(std::string_view id, std::string_view query) {
  const auto leaf = id.find_last_of('/') + 1;
  int score = 0;
  std::size_t at = Anchor(id, query);
  std::size_t previous = std::string_view::npos;
  for (const char wanted : query) {
    if (wanted == ' ') continue;
    while (at < id.size() && Lower(id[at]) != Lower(wanted)) ++at;
    if (at == id.size()) return std::nullopt;
    if (previous != std::string_view::npos && at == previous + 1) score += 8;
    if (at == 0 ||
        std::string_view(" /-_.").find(id[at - 1]) != std::string_view::npos) {
      score += 6;
    }
    if (at >= leaf) score += 2;
    previous = at++;
  }
  return score * 256 - static_cast<int>(std::min<std::size_t>(id.size(), 255));
}

// Scanning from the filename first keeps it from being shadowed by folders.
std::optional<int> BestScore(std::string_view id, std::string_view query) {
  const auto leaf = id.find_last_of('/') + 1;
  const auto whole = Score(id, query);
  if (leaf == 0 || !whole) return whole;
  const auto name = Score(id.substr(leaf), query);
  return name ? std::max(*whole, *name + 1024) : whole;
}

}  // namespace

std::vector<TreeRow> BuildTree(const std::vector<std::string>& ids,
                               const std::set<std::string>& collapsed) {
  std::vector<TreeRow> rows;
  std::vector<std::string> open;
  for (const auto& id : ids) {
    std::size_t start = 0;
    int depth = 0;
    bool hidden = false;
    for (auto end = id.find('/'); end != std::string::npos && !hidden;
         end = id.find('/', start), ++depth) {
      const auto folder = id.substr(0, end);
      const auto level = static_cast<std::size_t>(depth);
      if (level >= open.size() || open[level] != folder) {
        open.resize(level);
        open.push_back(folder);
        rows.push_back(
            {folder, id.substr(start, end - start), depth, /*folder=*/true});
      }
      hidden = collapsed.count(folder) > 0;
      start = end + 1;
    }
    if (hidden || start == id.size()) continue;
    open.resize(static_cast<std::size_t>(depth));
    rows.push_back({id, id.substr(start), depth, /*folder=*/false});
  }
  return rows;
}

void RevealPath(std::set<std::string>& collapsed, std::string_view path) {
  for (auto slash = path.find('/'); slash != std::string_view::npos;
       slash = path.find('/', slash + 1)) {
    collapsed.erase(std::string(path.substr(0, slash)));
  }
}

void MoveCollapsed(std::set<std::string>& collapsed, std::string_view from,
                   std::string_view to) {
  const auto inside = std::string(from) + "/";
  std::set<std::string> moved;
  for (const auto& folder : collapsed) {
    moved.insert((folder + "/").starts_with(inside)
                     ? std::string(to) + folder.substr(from.size())
                     : folder);
  }
  collapsed = std::move(moved);
}

std::vector<std::string> FuzzyFilter(const std::vector<std::string>& ids,
                                     std::string_view query) {
  std::vector<std::pair<int, std::string>> scored;
  for (const auto& id : ids) {
    if (const auto score = BestScore(id, query)) {
      scored.emplace_back(*score, id);
    }
  }
  if (query.find_first_not_of(' ') != std::string_view::npos) {
    std::stable_sort(scored.begin(), scored.end(),
                     [](const auto& left, const auto& right) {
                       return left.first > right.first;
                     });
  }
  std::vector<std::string> result;
  result.reserve(scored.size());
  for (auto& entry : scored) result.push_back(std::move(entry.second));
  return result;
}

}  // namespace mandua
