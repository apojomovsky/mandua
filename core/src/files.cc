#include "mandua/files.h"

#include <fstream>
#include <random>
#include <stdexcept>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#endif

#include "mandua/language.h"
#include "mandua/places.h"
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

class TemporaryDirectory {
 public:
  explicit TemporaryDirectory(const std::filesystem::path& root) {
    std::random_device random;
    for (int attempt = 0; attempt < 32; ++attempt) {
      path_ = root / (".mandua-tmp-" + std::to_string(random()) + "-" +
                      std::to_string(random()));
      if (std::filesystem::create_directory(path_)) return;
    }
    throw std::runtime_error(Tr("Could not create temporary note directory"));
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
        Tr("Cannot replace note"), source, destination,
        std::error_code(static_cast<int>(GetLastError()),
                        std::system_category()));
  }
#else
  std::filesystem::rename(source, destination);
#endif
}

}  // namespace

bool IsSafeRelativePath(std::string_view path) {
  if (!IsValidUtf8(path) || HasControl(path) ||
      path.find('\\') != std::string_view::npos)
    return false;
  while (true) {
    const auto end = path.find('/');
    const auto part = path.substr(0, end);
    if (part.empty() || part.front() == '.') return false;
    if (end == std::string_view::npos) return true;
    path.remove_prefix(end + 1);
  }
}

std::filesystem::path PathFromUtf8(std::string_view text) {
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::filesystem::path HostPath(const std::filesystem::path& root,
                               const std::filesystem::path& relative) {
  const auto& shown = CurrentPlaces().shown_notes;
  const auto base = shown.empty() ? std::filesystem::absolute(root) : shown;
  return relative.empty() ? base : base / relative;
}

std::filesystem::path TypedPath(std::string_view typed) {
  auto path = PathFromUtf8(typed);
  if (typed == "~" || typed.starts_with("~/")) {
    path = CurrentPlaces().home / PathFromUtf8(typed.substr(1)).relative_path();
  }
  return std::filesystem::absolute(path).lexically_normal();
}

std::string ShortPath(const std::filesystem::path& path) {
  const auto text = path.lexically_normal().generic_u8string();
  std::string shown(text.begin(), text.end());
  while (shown.size() > 1 && shown.ends_with('/')) shown.pop_back();
  const auto& places = CurrentPlaces();
  const std::string home =
      (places.shown_home.empty() ? places.home : places.shown_home).string();
  std::string_view base = home;
  while (base.ends_with('/')) base.remove_suffix(1);
  if (base.empty() || !shown.starts_with(base)) return shown;
  if (shown.size() > base.size() && shown[base.size()] != '/') return shown;
  return "~" + shown.substr(base.size());
}

std::mutex& FilesMutex() {
  static std::mutex mutex;
  return mutex;
}

std::vector<std::string> ReadLines(const std::filesystem::path& path) {
  std::vector<std::string> lines;
  std::ifstream input(path, std::ios::binary);
  std::string line;
  while (std::getline(input, line)) {
    if (line.ends_with('\r')) line.pop_back();
    if (!line.empty()) lines.push_back(std::move(line));
  }
  return lines;
}

void WriteFileAtomically(const std::filesystem::path& destination,
                         std::string_view bytes) {
  std::filesystem::create_directories(destination.parent_path());
  const TemporaryDirectory temporary(destination.parent_path());
  const auto source = temporary.Path() / "note";
  std::ofstream output(source, std::ios::binary | std::ios::trunc);
  if (!output) throw std::runtime_error(Tr("Cannot create temporary note"));
  output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  output.close();
  if (!output) throw std::runtime_error(Tr("Cannot write temporary note"));
  ReplaceFile(source, destination);
}

}  // namespace mandua
