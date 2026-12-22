#include "mandua/workspace.h"

#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

#include "mandua/search_index.h"

namespace mandua {
namespace {

char Lower(char c) {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

std::string Lowercase(std::string_view text) {
  std::string result(text);
  std::transform(result.begin(), result.end(), result.begin(), Lower);
  return result;
}

std::string_view Trim(std::string_view text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) return {};
  return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

std::string Title(std::string_view contents, const std::string& fallback) {
  while (!contents.empty()) {
    const auto end = contents.find('\n');
    auto line = Trim(contents.substr(0, end));
    line.remove_prefix(std::min(line.find_first_not_of('#'), line.size()));
    line = Trim(line);
    if (!line.empty()) return std::string(line);
    if (end == std::string_view::npos) break;
    contents.remove_prefix(end + 1);
  }
  return fallback;
}

std::string Slug(std::string_view name) {
  std::string id;
  for (const char c : Trim(name)) {
    const char lower = Lower(c);
    if ((lower >= 'a' && lower <= 'z') || (c >= '0' && c <= '9') || c == '_') {
      id += lower;
    } else if (static_cast<unsigned char>(c) >= 0x80) {
      throw std::invalid_argument("Use ASCII letters and digits in names");
    } else if (!id.empty() && id.back() != '-') {
      id += '-';
    }
  }
  while (!id.empty() && id.back() == '-') id.pop_back();
  return id;
}

}  // namespace

Workspace::Workspace(const std::filesystem::path& root)
    : root_(root), store_(root) {}

Workspace::~Workspace() = default;

std::vector<NoteSummary> Workspace::notes(std::string_view query) {
  std::set<std::string> matches;
  const auto needle = Lowercase(Trim(query));
  if (!needle.empty()) {
    if (!index_) {
      index_ = std::make_unique<SearchIndex>(root_ / ".mandua/index.sqlite");
    }
    if (index_stale_) {
      index_->refresh(store_);
      index_stale_ = false;
    }
    for (auto& id : index_->search(needle)) matches.insert(std::move(id));
  }
  std::vector<NoteSummary> result;
  for (const auto& id : store_.list()) {
    if (!needle.empty() && !matches.count(id) &&
        Lowercase(id).find(needle) == std::string::npos) {
      continue;
    }
    result.push_back({id, Title(store_.read(id).value_or(""), id)});
  }
  return result;
}

std::optional<std::string> Workspace::read(std::string_view id) const {
  return store_.read(id);
}

std::string Workspace::create(std::string_view name) {
  const auto id = Slug(name);
  if (id.empty()) throw std::invalid_argument("The name needs letters");
  if (store_.read(id)) {
    throw std::invalid_argument("A note named " + id + " already exists");
  }
  store_.save(id, "# " + std::string(Trim(name)) + "\n\n");
  invalidate_index();
  return id;
}

SaveResult Workspace::save(std::string_view id, std::string_view original,
                           std::string_view edited) {
  const auto current = store_.read(id);
  SaveResult result{std::string(id), false};
  if (current && *current != original && *current != edited) {
    result = {std::string(id) + "-conflict", true};
    for (int n = 2; store_.read(result.id); ++n) {
      result.id = std::string(id) + "-conflict-" + std::to_string(n);
    }
  }
  store_.save(result.id, edited);
  invalidate_index();
  return result;
}

bool Workspace::trash(std::string_view id) {
  if (!store_.read(id)) return false;
  const auto directory = root_ / ".trash";
  std::filesystem::create_directory(directory);
  const std::string name(id);
  auto destination = directory / (name + ".md");
  for (int n = 2; std::filesystem::exists(destination); ++n) {
    destination = directory / (name + "-" + std::to_string(n) + ".md");
  }
  std::filesystem::rename(root_ / (name + ".md"), destination);
  invalidate_index();
  return true;
}

}  // namespace mandua
