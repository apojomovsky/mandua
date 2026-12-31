#include "mandua/markdown_store.h"

#ifdef __unix__
#include <sys/stat.h>
#endif

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/notes_folder.h"

namespace mandua {
namespace {

// Calls visit(id, entry) for every note below the root.
template <typename Visit>
void Walk(const std::filesystem::path& root, Visit visit) {
  std::filesystem::recursive_directory_iterator entries(
      root, std::filesystem::directory_options::skip_permission_denied);
  for (auto at = begin(entries); at != end(entries); ++at) {
    const auto& path = at->path();
    if (path.filename().native().front() == '.') {
      if (at->is_directory()) at.disable_recursion_pending();
      continue;
    }
    // Unlike symlink_status, these do not ask the disk again.
    if (path.extension() != ".md" || at->is_symlink() ||
        !at->is_regular_file()) {
      continue;
    }
    auto relative = path.lexically_relative(root);
    const auto utf8 = relative.replace_extension().generic_u8string();
    std::string id(utf8.begin(), utf8.end());
    if (IsSafeRelativePath(id)) visit(std::move(id), *at);
  }
}

// When a file was written and its size, or nothing if it is no longer there.
std::optional<std::pair<std::filesystem::file_time_type, std::uintmax_t>>
StampOf(const std::filesystem::directory_entry& entry) {
#ifdef __unix__
  // The library would ask the disk once for each, and there may be many notes.
  struct stat status{};
  if (::stat(entry.path().c_str(), &status) != 0) return std::nullopt;
  const auto since = std::chrono::seconds(status.st_mtim.tv_sec) +
                     std::chrono::nanoseconds(status.st_mtim.tv_nsec);
  const auto modified = std::chrono::file_clock::from_sys(
      std::chrono::sys_time<std::chrono::nanoseconds>(since));
  return std::pair(
      std::chrono::time_point_cast<std::filesystem::file_time_type::duration>(
          modified),
      static_cast<std::uintmax_t>(status.st_size));
#else
  std::error_code no_time;
  std::error_code no_size;
  const auto modified = entry.last_write_time(no_time);
  const auto size = entry.file_size(no_size);
  if (no_time || no_size) return std::nullopt;
  return std::pair(modified, size);
#endif
}

}  // namespace

MarkdownStore::MarkdownStore(std::filesystem::path root)
    : root_(std::move(root)) {
  if (IsMissing(root_)) {
    throw std::runtime_error(Tr("Your notes folder is not here") + ". " +
                             TellMissing(root_));
  }
  CreateFolders(root_);
  if (!std::filesystem::is_directory(root_)) {
    throw std::filesystem::filesystem_error(
        Tr("Note root is not a directory"), root_,
        std::make_error_code(std::errc::not_a_directory));
  }
}

std::filesystem::path MarkdownStore::NotePath(std::string_view id) const {
  if (!IsSafeRelativePath(id))
    throw std::invalid_argument(Tr("Invalid note identifier"));
  const auto relative = PathFromUtf8(std::string(id) + ".md");
  auto parent = root_;
  for (const auto& part : relative.parent_path()) {
    parent /= part;
    const auto status = std::filesystem::symlink_status(parent);
    if (std::filesystem::exists(status) &&
        !std::filesystem::is_directory(status)) {
      throw std::runtime_error(
          Tr("Note folder is not a directory: {0}", parent.string()));
    }
  }
  return root_ / relative;
}

std::optional<std::string> MarkdownStore::Read(std::string_view id) const {
  const auto path = NotePath(id);
  const auto status = std::filesystem::symlink_status(path);
  if (!std::filesystem::exists(status)) return std::nullopt;
  if (!std::filesystem::is_regular_file(status))
    throw std::runtime_error(
        Tr("Note is not a regular file: {0}", path.string()));
  std::ifstream input(path, std::ios::binary);
  if (!input)
    throw std::runtime_error(Tr("Cannot open note: {0}", path.string()));
  std::string contents((std::istreambuf_iterator<char>(input)),
                       std::istreambuf_iterator<char>());
  if (input.bad())
    throw std::runtime_error(Tr("Cannot read note: {0}", path.string()));
  return contents;
}

void MarkdownStore::Save(std::string_view id, std::string_view markdown) const {
  WriteFileAtomically(NotePath(id), markdown);
}

void MarkdownStore::Correct(std::string_view id,
                            std::string_view markdown) const {
  const auto path = NotePath(id);
  std::error_code unknown;
  const auto before = std::filesystem::last_write_time(path, unknown);
  Save(id, markdown);
  if (unknown) return;
  std::error_code ignored;
  // A bit later, as the index sees by the date that a file is another.
  std::filesystem::last_write_time(path, before + std::chrono::milliseconds(1),
                                   ignored);
}

std::vector<std::string> MarkdownStore::List() const {
  std::vector<std::string> ids;
  Walk(root_, [&](std::string id, const auto&) {
    ids.push_back(std::move(id));
  });
  std::sort(ids.begin(), ids.end());
  return ids;
}

std::vector<NoteStamp> MarkdownStore::Stamps() const {
  std::vector<NoteStamp> stamps;
  Walk(root_, [&](std::string id, const auto& entry) {
    if (const auto stamp = StampOf(entry)) {
      stamps.push_back({std::move(id), stamp->first, stamp->second});
    }
  });
  std::sort(stamps.begin(), stamps.end(),
            [](const NoteStamp& left, const NoteStamp& right) {
              return left.id < right.id;
            });
  return stamps;
}

std::vector<std::string> MarkdownStore::EmptyFolders() const {
  std::vector<std::string> folders;
  // The contents of a folder come right after it.
  std::optional<std::string> last;
  int depth = 0;
  const auto flush = [&] {
    if (last && IsSafeRelativePath(*last)) folders.push_back(std::move(*last));
    last.reset();
  };
  std::filesystem::recursive_directory_iterator entries(
      root_, std::filesystem::directory_options::skip_permission_denied);
  for (auto at = begin(entries); at != end(entries); ++at) {
    const auto& path = at->path();
    // Unlike symlink_status, these do not ask the disk again.
    const bool folder = !at->is_symlink() && at->is_directory();
    if (path.filename().native().front() == '.') {
      if (folder) at.disable_recursion_pending();
      continue;
    }
    if (at.depth() > depth) last.reset();
    flush();
    if (!folder) continue;
    depth = at.depth();
    const auto utf8 = path.lexically_relative(root_).generic_u8string();
    last.emplace(utf8.begin(), utf8.end());
  }
  flush();
  std::sort(folders.begin(), folders.end());
  return folders;
}

std::filesystem::path MarkdownStore::FolderPath(std::string_view path) const {
  if (!IsSafeRelativePath(path)) {
    throw std::invalid_argument(Tr("Not a usable folder name: {0}", path));
  }
  // Checks that nothing on the way is a link or a file.
  return NotePath(std::string(path) + "/note").parent_path();
}

void MarkdownStore::CreateFolder(std::string_view path) const {
  const auto folder = FolderPath(path);
  if (std::filesystem::exists(folder)) {
    throw std::invalid_argument(Tr("A folder named {0} already exists", path));
  }
  CreateFolders(folder);
}

void MarkdownStore::RemoveFolder(std::string_view path) const {
  const auto folder = FolderPath(path);
  if (!std::filesystem::exists(folder)) {
    throw std::invalid_argument(Tr("Folder not found: {0}", path));
  }
  if (!std::filesystem::is_empty(folder)) {
    throw std::invalid_argument(Tr("The folder {0} is not empty", path));
  }
  // Fails rather than lose a file that appeared meanwhile.
  std::filesystem::remove(folder);
}

bool MarkdownStore::Remove(std::string_view id) const {
  const auto path = NotePath(id);
  const auto status = std::filesystem::symlink_status(path);
  if (!std::filesystem::exists(status)) return false;
  if (!std::filesystem::is_regular_file(status))
    throw std::runtime_error(
        Tr("Note is not a regular file: {0}", path.string()));
  return std::filesystem::remove(path);
}

void MarkdownStore::Rename(std::string_view from, std::string_view to) const {
  const auto source = NotePath(from);
  const auto destination = NotePath(to);
  if (std::filesystem::exists(std::filesystem::symlink_status(destination))) {
    throw std::invalid_argument(Tr("A note named {0} already exists", to));
  }
  CreateFolders(destination.parent_path());
  std::filesystem::rename(source, destination);
}

}  // namespace mandua
