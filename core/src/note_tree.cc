#include "mandua/note_tree.h"

#include <utility>

#include "mandua/note_versions.h"

namespace mandua {
std::vector<TreeRow> BuildTree(const std::vector<std::string>& ids,
                               const std::set<std::string>& collapsed) {
  std::vector<TreeRow> rows;
  const auto versions = CountVersions(ids);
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
    if (const auto at = versions.find(id); at != versions.end()) {
      rows.back().versions = at->second;
    }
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

}  // namespace mandua
