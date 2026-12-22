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

namespace mandua {
namespace {

bool valid_id(std::string_view id) {
  return !id.empty() && std::all_of(id.begin(), id.end(), [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '-';
  });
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
  const std::filesystem::path& path() const { return path_; }

 private:
  std::filesystem::path path_;
};

void replace_file(const std::filesystem::path& source,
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

std::filesystem::path MarkdownStore::note_path(std::string_view id) const {
  if (!valid_id(id)) throw std::invalid_argument("Invalid note identifier");
  return root_ / (std::string(id) + ".md");
}

std::optional<std::string> MarkdownStore::read(std::string_view id) const {
  const auto path = note_path(id);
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

void MarkdownStore::save(std::string_view id, std::string_view markdown) const {
  const auto destination = note_path(id);
  TemporaryDirectory temporary(root_);
  const auto source = temporary.path() / "note";
  std::ofstream output(source, std::ios::binary | std::ios::trunc);
  if (!output) throw std::runtime_error("Cannot create temporary note");
  output.write(markdown.data(), static_cast<std::streamsize>(markdown.size()));
  output.close();
  if (!output) throw std::runtime_error("Cannot write temporary note");
  replace_file(source, destination);
}

std::vector<std::string> MarkdownStore::list() const {
  std::vector<std::string> ids;
  for (const auto& entry : std::filesystem::directory_iterator(root_)) {
    if (!std::filesystem::is_regular_file(entry.symlink_status()) ||
        entry.path().extension() != ".md") {
      continue;
    }
    auto id = entry.path().stem().string();
    if (valid_id(id)) ids.push_back(std::move(id));
  }
  std::sort(ids.begin(), ids.end());
  return ids;
}

bool MarkdownStore::remove(std::string_view id) const {
  const auto path = note_path(id);
  const auto status = std::filesystem::symlink_status(path);
  if (!std::filesystem::exists(status)) return false;
  if (!std::filesystem::is_regular_file(status))
    throw std::runtime_error("Note is not a regular file: " + path.string());
  return std::filesystem::remove(path);
}

}  // namespace mandua
