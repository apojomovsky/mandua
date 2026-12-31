#include "mandua/note_tree.h"

#include <algorithm>
#include <utility>

#include "mandua/files.h"
#include "mandua/fuzzy.h"
#include "mandua/language.h"
#include "mandua/note_versions.h"

namespace mandua {
std::vector<TreeRow> BuildTree(const std::vector<std::string>& ids,
                               const std::set<std::string>& collapsed,
                               const NoteDates& dates) {
  std::vector<TreeRow> rows;
  const auto date = [&dates](TreeRow& row) {
    if (dates.empty()) return;
    const auto at = dates.find(row.folder ? row.path + "/" : row.path);
    if (at != dates.end()) row.changed = at->second;
  };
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
        date(rows.back());
      }
      hidden = collapsed.count(folder) > 0;
      start = end + 1;
    }
    if (hidden || start == id.size()) continue;
    open.resize(static_cast<std::size_t>(depth));
    rows.push_back({id, id.substr(start), depth, /*folder=*/false});
    date(rows.back());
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

std::set<std::string> AllFolders(const std::vector<std::string>& ids) {
  std::set<std::string> folders;
  for (const auto& id : ids) {
    for (auto slash = id.find('/'); slash != std::string::npos;
         slash = id.find('/', slash + 1)) {
      folders.insert(id.substr(0, slash));
    }
  }
  return folders;
}

std::vector<FolderChoice> FoldersFor(const std::vector<std::string>& ids,
                                     const std::vector<std::string>& moving,
                                     std::string_view query) {
  const auto has_all = [&moving](std::string_view folder) {
    return std::all_of(moving.begin(), moving.end(), [&](const auto& id) {
      const auto slash = id.find_last_of('/');
      return folder == (slash == std::string::npos
                            ? std::string_view()
                            : std::string_view(id).substr(0, slash));
    });
  };
  const std::string outside = Tr("No folder");
  const auto folders = AllFolders(ids);
  std::vector<std::string> labels;
  if (!has_all("")) labels.push_back(outside);
  for (const auto& folder : folders) {
    if (!has_all(folder) && folder != outside) labels.push_back(folder);
  }
  std::vector<FolderChoice> choices;
  for (auto& label : FuzzyFilter(labels, query)) {
    choices.push_back({label == outside ? "" : label, std::move(label)});
  }
  const auto first = query.find_first_not_of(" \t/");
  const std::string wanted(
      first == std::string_view::npos
          ? std::string_view()
          : query.substr(first, query.find_last_not_of(" \t/") - first + 1));
  if (!wanted.empty() && !folders.contains(wanted) && wanted != outside) {
    choices.push_back({wanted, Tr("Create folder \"{0}\"", wanted), true});
  }
  return choices;
}

std::string AboutMove(std::size_t count, std::string_view folder) {
  if (folder.empty()) {
    return Trn(count, "{0} note is in no folder now",
               "{0} notes are in no folder now");
  }
  return Trn(count, "{0} note is in {1} now", "{0} notes are in {1} now",
             folder);
}

std::set<std::string> FoldedFolders(const std::filesystem::path& root) {
  try {
    const auto lines = ReadLines(root / ".mandua/folded");
    return {lines.begin(), lines.end()};
  } catch (const std::exception&) {
    return {};
  }
}

void KeepFoldedFolders(const std::filesystem::path& root,
                       const std::set<std::string>& collapsed) {
  if (collapsed == FoldedFolders(root)) return;
  std::vector<std::string> lines;
  for (const auto& path : collapsed) {
    if (path.find('\n') == std::string::npos) lines.push_back(path);
  }
  WriteLines(root / ".mandua/folded", lines);
}

}  // namespace mandua
