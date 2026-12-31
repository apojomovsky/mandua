#include "mandua/note_versions.h"

#include <algorithm>

#include "mandua/language.h"

namespace mandua {
namespace {

constexpr std::string_view kEnding = "-conflict";

}  // namespace

std::string SharedName(std::string_view id) {
  auto name = id;
  const auto digits = name.find_last_not_of("0123456789");
  if (digits != std::string_view::npos && digits + 1 < name.size() &&
      name[digits] == '-') {
    name = name.substr(0, digits);
  }
  if (!name.ends_with(kEnding)) return std::string(id);
  name.remove_suffix(kEnding.size());
  // One that is only the ending has a name of its own.
  return std::string(name.empty() || name.ends_with('/') ? id : name);
}

std::map<std::string, std::size_t> CountVersions(
    const std::vector<std::string>& ids) {
  std::map<std::string, std::vector<std::string>> copies;
  for (const auto& id : ids) {
    // Most notes have none, so only those that say it are looked at.
    if (id.find(kEnding) == std::string::npos) continue;
    auto name = SharedName(id);
    if (name != id) copies[std::move(name)].push_back(id);
  }
  std::map<std::string, std::size_t> counts;
  if (copies.empty()) return counts;
  for (const auto& id : ids) {
    if (const auto at = copies.find(id); at != copies.end()) {
      at->second.push_back(id);
    }
  }
  for (const auto& [name, versions] : copies) {
    if (versions.size() < 2) continue;
    for (const auto& id : versions) counts[id] = versions.size();
  }
  return counts;
}

std::vector<std::string> OtherVersions(const std::vector<std::string>& ids,
                                       std::string_view id) {
  const auto name = SharedName(id);
  std::vector<std::string> others;
  for (const auto& other : ids) {
    if (other != id && other.starts_with(name) && SharedName(other) == name) {
      others.push_back(other);
    }
  }
  std::sort(others.begin(), others.end());
  return others;
}

std::string VersionsLabel(std::size_t count) {
  return Trn(count, "{0} version", "{0} versions");
}

std::string TellVersions(std::size_t count) {
  return count == 2 ? Tr("This note has two versions. It was changed in two "
                         "places at once.")
                    : Tr("This note has {0} versions. It was changed in "
                         "several places at once.",
                         count);
}

std::pair<std::string, std::string> AskToKeep(
    std::string_view id, const std::vector<std::string>& others) {
  return {Tr("Keep this version?"),
          Trn(others.size(),
              "It stays as {1}, on all your devices. The other one goes to "
              "the trash.",
              "It stays as {1}, on all your devices. The other {0} go to the "
              "trash.",
              SharedName(id))};
}

}  // namespace mandua
