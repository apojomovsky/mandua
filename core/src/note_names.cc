#include "mandua/note_names.h"

#include <algorithm>
#include <map>
#include <set>
#include <string_view>

namespace mandua {
namespace {

// The last folders of a path, or all of them.
std::string_view LastFolders(std::string_view folder, std::size_t count) {
  std::size_t at = folder.size();
  while (count-- > 0) {
    at = at == 0 ? std::string_view::npos : folder.rfind('/', at - 1);
    if (at == std::string_view::npos) return folder;
  }
  return folder.substr(at + 1);
}

}  // namespace

std::vector<std::string> NamesApart(const std::vector<std::string>& ids) {
  std::map<std::string_view, std::set<std::string_view>> folders;
  const auto split = [](std::string_view id) {
    const auto slash = id.rfind('/');
    return slash == std::string_view::npos
               ? std::pair(id, std::string_view())
               : std::pair(id.substr(slash + 1), id.substr(0, slash));
  };
  for (const auto& id : ids) {
    const auto [name, folder] = split(id);
    folders[name].insert(folder);
  }
  std::vector<std::string> names;
  names.reserve(ids.size());
  for (const auto& id : ids) {
    const auto [name, folder] = split(id);
    names.emplace_back(name);
    const auto& all = folders[name];
    if (all.size() < 2 || folder.empty()) continue;
    std::string_view shown;
    for (std::size_t count = 1; shown.size() < folder.size(); ++count) {
      shown = LastFolders(folder, count);
      if (std::ranges::count_if(all, [&](std::string_view other) {
            return LastFolders(other, count) == shown;
          }) == 1) {
        break;
      }
    }
    names.back().append(" — ").append(shown);
  }
  return names;
}

std::vector<Span> CutMarks(const std::vector<Span>& marks, Span cut,
                           std::size_t length) {
  std::vector<Span> left;
  const auto add = [&left](std::size_t begin, std::size_t end) {
    if (begin < end) left.push_back({begin, end});
  };
  const std::size_t after = cut.begin + length;
  for (const auto& mark : marks) {
    add(mark.begin, std::min(mark.end, cut.begin));
    if (mark.end > cut.end) {
      add(std::max(mark.begin, cut.end) - cut.end + after,
          mark.end - cut.end + after);
    }
  }
  return left;
}

}  // namespace mandua
