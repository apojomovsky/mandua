#include "mandua/workspace.h"

#include <algorithm>
#include <iterator>
#include <set>
#include <stdexcept>
#include <utility>

#include "mandua/files.h"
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

// Orders identifiers as a file tree: at each level folders precede notes.
bool TreeOrder(std::string_view left, std::string_view right) {
  while (true) {
    const auto left_end = left.find('/');
    const auto right_end = right.find('/');
    const bool left_folder = left_end != std::string_view::npos;
    const bool right_folder = right_end != std::string_view::npos;
    if (left_folder != right_folder) return left_folder;
    const auto left_part = left.substr(0, left_end);
    const auto right_part = right.substr(0, right_end);
    if (left_part != right_part || !left_folder) return left_part < right_part;
    left.remove_prefix(left_end + 1);
    right.remove_prefix(right_end + 1);
  }
}

std::string TrimParts(std::string_view name) {
  std::string id;
  while (true) {
    const auto end = name.find('/');
    const auto part = Trim(name.substr(0, end));
    if (part.empty()) throw std::invalid_argument("The name is incomplete");
    id += part;
    if (end == std::string_view::npos) return id;
    id += '/';
    name.remove_prefix(end + 1);
  }
}

}  // namespace

Workspace::Workspace(const std::filesystem::path& root)
    : root_(root), store_(root) {}

Workspace::~Workspace() = default;

std::vector<std::string> Workspace::Notes(std::string_view query) {
  const auto needle = Lowercase(Trim(query));
  if (needle.empty()) {
    auto result = store_.List();
    std::sort(result.begin(), result.end(), TreeOrder);
    return result;
  }
  if (!index_) {
    index_ = std::make_unique<SearchIndex>(root_ / ".mandua/index.sqlite");
  }
  // The listing is reused while the user types, as long as the index is.
  if (index_stale_) {
    ids_ = index_->Refresh(store_);
    std::sort(ids_.begin(), ids_.end(), TreeOrder);
    index_stale_ = false;
  }
  std::set<std::string> matches;
  for (auto& id : index_->Search(needle)) matches.insert(std::move(id));
  std::vector<std::string> result;
  std::copy_if(ids_.begin(), ids_.end(), std::back_inserter(result),
               [&](const std::string& id) {
                 return matches.count(id) != 0 ||
                        Lowercase(id).find(needle) != std::string::npos;
               });
  return result;
}

std::optional<std::string> Workspace::Read(std::string_view id) const {
  return store_.Read(id);
}

std::string Workspace::Create(std::string_view name) {
  const auto id = TrimParts(name);
  if (store_.Read(id)) {
    throw std::invalid_argument("A note named " + id + " already exists");
  }
  {
    const std::lock_guard lock(FilesMutex());
    store_.Save(id, "# " + id.substr(id.find_last_of('/') + 1) + "\n\n");
  }
  Announce();
  return id;
}

SaveResult Workspace::Save(std::string_view id, std::string_view original,
                           std::string_view edited) {
  SaveResult result{std::string(id), false};
  {
    const std::lock_guard lock(FilesMutex());
    const auto current = store_.Read(id);
    if (current && *current != original && *current != edited) {
      result = {std::string(id) + "-conflict", true};
      for (int n = 2; store_.Read(result.id); ++n) {
        result.id = std::string(id) + "-conflict-" + std::to_string(n);
      }
    }
    store_.Save(result.id, edited);
  }
  Announce();
  return result;
}

Attachment Workspace::Attach(std::string_view id, std::string_view name,
                             std::string_view bytes) {
  auto attachment = SaveAttachment(root_, id, name, bytes);
  Announce();
  return attachment;
}

void Workspace::Announce() {
  InvalidateIndex();
  if (changed_) changed_();
}

std::string Workspace::Rename(std::string_view id, std::string_view name) {
  if (!store_.Read(id)) {
    throw std::invalid_argument("Note not found: " + std::string(id));
  }
  auto renamed = TrimParts(name);
  if (renamed != id) {
    {
      const std::lock_guard lock(FilesMutex());
      store_.Rename(id, renamed);
      if (const auto contents = store_.Read(renamed)) {
        const auto relinked = RelinkAttachments(*contents, id, renamed);
        if (relinked != *contents) store_.Save(renamed, relinked);
      }
    }
    Announce();
  }
  return renamed;
}

bool Workspace::Trash(std::string_view id) {
  if (!store_.Read(id)) return false;
  const auto relative = [](const std::string& name) {
    return std::filesystem::path(std::u8string(name.begin(), name.end()));
  };
  const std::string name(id);
  const auto directory = root_ / ".trash";
  auto destination = directory / relative(name + ".md");
  for (int n = 2; std::filesystem::exists(destination); ++n) {
    destination = directory / relative(name + "-" + std::to_string(n) + ".md");
  }
  std::filesystem::create_directories(destination.parent_path());
  {
    const std::lock_guard lock(FilesMutex());
    std::filesystem::rename(root_ / relative(name + ".md"), destination);
  }
  Announce();
  return true;
}

}  // namespace mandua
