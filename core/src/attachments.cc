#include "mandua/attachments.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <system_error>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/markdown.h"
#include "mandua/text.h"

namespace mandua {
namespace {

namespace fs = std::filesystem;

constexpr std::size_t kMaxName = 120;
constexpr std::size_t kMaxExtension = 16;

// The way from a note up to the folder holding `assets`.
std::string Assets(std::string_view note_id) {
  std::string path;
  for (auto depth = std::count(note_id.begin(), note_id.end(), '/'); depth > 0;
       --depth) {
    path += "../";
  }
  return path + "assets/";
}

// A name that needs no escaping in a Markdown link.
std::string CleanName(std::string_view name) {
  name = name.substr(name.find_last_of("/\\") + 1);
  const bool utf8 = IsValidUtf8(name);
  std::string clean;
  for (const char c : name) {
    const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                       (c >= '0' && c <= '9') || c == '.' || c == '_';
    const bool letter = utf8 && static_cast<unsigned char>(c) >= 0x80;
    clean += plain || letter ? c : '-';
  }
  const auto first = clean.find_first_not_of(".-");
  clean.erase(0, std::min(first, clean.size()));
  // C1 controls are valid UTF-8 but not valid names.
  if (clean.empty() || !IsSafeRelativePath(clean)) return "file";
  return clean;
}

struct Name {
  std::string stem;
  std::string extension;
};

Name Split(const std::string& name) {
  auto dot = name.find_last_of('.');
  if (dot == std::string::npos || name.size() - dot > kMaxExtension) {
    dot = name.size();
  }
  Name split{name.substr(0, dot), name.substr(dot)};
  if (split.stem.size() > kMaxName - kMaxExtension) {
    auto end = kMaxName - kMaxExtension;
    // Do not cut a UTF-8 sequence in half.
    while ((static_cast<unsigned char>(split.stem[end]) & 0xC0) == 0x80) --end;
    split.stem.resize(end);
  }
  return split;
}

bool Holds(const fs::path& path, std::string_view bytes) {
  std::error_code error;
  if (!fs::is_regular_file(fs::symlink_status(path, error)) ||
      fs::file_size(path, error) != bytes.size()) {
    return false;
  }
  std::ifstream input(path, std::ios::binary);
  return std::equal(std::istreambuf_iterator<char>(input), {}, bytes.begin(),
                    bytes.end());
}

bool IsPicture(std::string extension) {
  for (char& c : extension) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return extension == ".png" || extension == ".jpg" || extension == ".jpeg" ||
         extension == ".gif" || extension == ".webp" || extension == ".bmp" ||
         extension == ".svg";
}

}  // namespace

Attachment SaveAttachment(const fs::path& root, std::string_view note_id,
                          std::string_view name, std::string_view bytes) {
  if (!IsSafeRelativePath(note_id)) {
    throw std::invalid_argument(Tr("Unsafe note id"));
  }
  if (bytes.size() > kMaxAttachmentBytes) {
    throw std::invalid_argument(Tr("Attachments are limited to 32 MiB"));
  }
  const Name split = Split(CleanName(name));
  const std::lock_guard lock(FilesMutex());
  const auto folder = root / "assets";
  const auto status = fs::symlink_status(folder);
  if (fs::exists(status) && !fs::is_directory(status)) {
    throw std::runtime_error(Tr("assets is not a folder"));
  }
  std::string filename = split.stem + split.extension;
  for (int number = 2;; ++number) {
    const auto path = folder / PathFromUtf8(filename);
    if (Holds(path, bytes)) break;
    if (!fs::exists(fs::symlink_status(path))) {
      WriteFileAtomically(path, bytes);
      break;
    }
    filename = split.stem + "-" + std::to_string(number) + split.extension;
  }
  const bool picture = IsPicture(split.extension);
  return {"assets/" + filename, (picture ? "![" + split.stem : "[" + filename) +
                                    "](" + Assets(note_id) + filename + ")"};
}

std::optional<fs::path> LinkedFile(const fs::path& root,
                                   std::string_view note_id,
                                   std::string_view target) {
  const auto relative = markdown::LinkedPath(note_id, target);
  if (!relative) return std::nullopt;
  std::error_code error;
  const auto base = fs::canonical(root, error);
  if (error) return std::nullopt;
  const auto expected = base / PathFromUtf8(*relative);
  const auto path = fs::canonical(expected, error);
  // Resolving changes the path exactly when a symbolic link is involved.
  if (error || path != expected || !fs::is_regular_file(path, error)) {
    return std::nullopt;
  }
  return path;
}

std::string RelinkAttachments(std::string contents, std::string_view from,
                              std::string_view to) {
  const std::string before = "](" + Assets(from);
  const std::string after = "](" + Assets(to);
  if (before == after) return contents;
  for (auto at = contents.find(before); at != std::string::npos;
       at = contents.find(before, at + after.size())) {
    contents.replace(at, before.size(), after);
  }
  return contents;
}

}  // namespace mandua
