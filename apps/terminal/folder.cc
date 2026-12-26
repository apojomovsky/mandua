#include "terminal/folder.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include <tuple>

#include "mandua/attachments.h"
#include "mandua/language.h"

namespace mandua {

std::vector<FolderEntry> ListFolder(const std::filesystem::path& folder) {
  std::vector<FolderEntry> entries;
  std::error_code failure;
  std::filesystem::directory_iterator entry(folder, failure);
  for (; !failure && entry != std::filesystem::directory_iterator();
       entry.increment(failure)) {
    std::error_code ignored;
    FolderEntry found{entry->path().filename().string()};
    found.folder = entry->is_directory(ignored);
    if (!found.folder) {
      if (!entry->is_regular_file(ignored)) continue;
      found.size = entry->file_size(ignored);
      if (ignored) continue;
    }
    entries.push_back(std::move(found));
  }
  if (failure) {
    throw std::runtime_error(
        Tr("Cannot open {0}: {1}", folder.string(), failure.message()));
  }
  std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
    return std::tie(b.folder, a.name) < std::tie(a.folder, b.name);
  });
  return entries;
}

std::string ReadForNote(const std::filesystem::path& file) {
  // Reading anything else, such as a pipe, may never end.
  if (!std::filesystem::is_regular_file(file)) {
    throw std::runtime_error(Tr("Not a file: {0}", file.string()));
  }
  if (std::filesystem::file_size(file) > kMaxAttachmentBytes) {
    throw std::runtime_error(Tr("Attachments are limited to 32 MiB"));
  }
  std::ifstream input(file, std::ios::binary);
  std::string bytes{std::istreambuf_iterator<char>(input), {}};
  if (!input) throw std::runtime_error(Tr("Cannot read {0}", file.string()));
  return bytes;
}

std::string SizeText(std::uintmax_t bytes) {
  if (bytes < 1024) return std::to_string(bytes) + " B";
  const char* unit = "KB";
  bytes = (bytes + 1023) / 1024;
  if (bytes >= 1024) {
    unit = "MB";
    bytes = (bytes + 1023) / 1024;
  }
  return std::to_string(bytes) + " " + unit;
}

}  // namespace mandua
