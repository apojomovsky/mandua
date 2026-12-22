#include "mandua/markdown_store.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <random>
#include <stdexcept>
#include <system_error>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#endif

#include "mandua/text.h"

namespace mandua {
namespace {

// C0, DEL and C1 (encoded as C2 80..9F) control characters.
bool HasControl(std::string_view text) {
  for (std::size_t i = 0; i < text.size(); ++i) {
    const auto byte = static_cast<unsigned char>(text[i]);
    if (byte < 0x20 || byte == 0x7f) return true;
    if (byte == 0xc2 && static_cast<unsigned char>(text[i + 1]) < 0xa0)
      return true;
  }
  return false;
}

bool ValidId(std::string_view id) {
  if (!IsValidUtf8(id) || HasControl(id) ||
      id.find('\\') != std::string_view::npos)
    return false;
  while (true) {
    const auto end = id.find('/');
    const auto part = id.substr(0, end);
    if (part.empty() || part.front() == '.') return false;
    if (end == std::string_view::npos) return true;
    id.remove_prefix(end + 1);
  }
}

std::filesystem::path FromUtf8(const std::string& text) {
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

class TemporaryDirectory {
 public:
  explicit TemporaryDirectory(const std::filesystem::path& root) {
    std::random_device random;
    for (int attempt = 0; attempt < 32; ++attempt) {
      path_ = root / (".mandua-tmp-" + std::to_string(random()) + "-" +
                      std::to_string(random()));
      if (std::filesystem::create_directory(path_)) return;
    }
    throw std::runtime_error("Could not create temporary note directory");
  }
  ~TemporaryDirectory() {
    std::error_code error;
    std::filesystem::remove_all(path_, error);
  }
  const std::filesystem::path& Path() const { return path_; }

 private:
  std::filesystem::path path_;
};

void ReplaceFile(const std::filesystem::path& source,
                 const std::filesystem::path& destination) {
#ifdef _WIN32
  if (!MoveFileExW(source.c_str(), destination.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    throw std::filesystem::filesystem_error(
        "Cannot replace note", source, destination,
        std::error_code(static_cast<int>(GetLastError()),
                        std::system_category()));
  }
#else
  std::filesystem::rename(source, destination);
#endif
}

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
    if (!std::filesystem::is_regular_file(at->symlink_status()) ||
        path.extension() != ".md") {
      continue;
    }
    auto relative = path.lexically_relative(root);
    const auto utf8 = relative.replace_extension().generic_u8string();
    std::string id(utf8.begin(), utf8.end());
    if (ValidId(id)) visit(std::move(id), *at);
  }
}

}  // namespace

MarkdownStore::MarkdownStore(std::filesystem::path root)
    : root_(std::move(root)) {
  std::filesystem::create_directories(root_);
  if (!std::filesystem::is_directory(root_)) {
    throw std::filesystem::filesystem_error(
        "Note root is not a directory", root_,
        std::make_error_code(std::errc::not_a_directory));
  }
}

std::filesystem::path MarkdownStore::NotePath(std::string_view id) const {
  if (!ValidId(id)) throw std::invalid_argument("Invalid note identifier");
  const auto relative = FromUtf8(std::string(id) + ".md");
  auto parent = root_;
  for (const auto& part : relative.parent_path()) {
    parent /= part;
    const auto status = std::filesystem::symlink_status(parent);
    if (std::filesystem::exists(status) &&
        !std::filesystem::is_directory(status)) {
      throw std::runtime_error("Note folder is not a directory: " +
                               parent.string());
    }
  }
  return root_ / relative;
}

std::optional<std::string> MarkdownStore::Read(std::string_view id) const {
  const auto path = NotePath(id);
  const auto status = std::filesystem::symlink_status(path);
  if (!std::filesystem::exists(status)) return std::nullopt;
  if (!std::filesystem::is_regular_file(status))
    throw std::runtime_error("Note is not a regular file: " + path.string());
  std::ifstream input(path, std::ios::binary);
  if (!input) throw std::runtime_error("Cannot open note: " + path.string());
  std::string contents((std::istreambuf_iterator<char>(input)),
                       std::istreambuf_iterator<char>());
  if (input.bad())
    throw std::runtime_error("Cannot read note: " + path.string());
  return contents;
}

void MarkdownStore::Save(std::string_view id, std::string_view markdown) const {
  const auto destination = NotePath(id);
  std::filesystem::create_directories(destination.parent_path());
  TemporaryDirectory temporary(destination.parent_path());
  const auto source = temporary.Path() / "note";
  std::ofstream output(source, std::ios::binary | std::ios::trunc);
  if (!output) throw std::runtime_error("Cannot create temporary note");
  output.write(markdown.data(), static_cast<std::streamsize>(markdown.size()));
  output.close();
  if (!output) throw std::runtime_error("Cannot write temporary note");
  ReplaceFile(source, destination);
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
    std::error_code no_time;
    std::error_code no_size;
    const auto modified = entry.last_write_time(no_time);
    const auto size = entry.file_size(no_size);
    if (!no_time && !no_size) stamps.push_back({std::move(id), modified, size});
  });
  std::sort(stamps.begin(), stamps.end(),
            [](const NoteStamp& left, const NoteStamp& right) {
              return left.id < right.id;
            });
  return stamps;
}

bool MarkdownStore::Remove(std::string_view id) const {
  const auto path = NotePath(id);
  const auto status = std::filesystem::symlink_status(path);
  if (!std::filesystem::exists(status)) return false;
  if (!std::filesystem::is_regular_file(status))
    throw std::runtime_error("Note is not a regular file: " + path.string());
  return std::filesystem::remove(path);
}

}  // namespace mandua
