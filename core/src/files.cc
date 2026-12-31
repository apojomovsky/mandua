#include "mandua/files.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <fstream>
#include <random>
#include <stdexcept>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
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
    throw std::runtime_error(
        Tr("Could not create a temporary folder for the note"));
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

// Whether it looks like the second name, such as MANDUA~1, that Windows gives
// to files, which would lead to another one.
bool IsShortName(std::string_view part) {
  constexpr std::size_t longest = 8;
  const auto name = part.substr(0, part.find('.'));
  const auto mark = name.rfind('~');
  return name.size() <= longest && mark != std::string_view::npos &&
         mark + 1 < name.size() &&
         name.find_first_not_of("0123456789", mark + 1) ==
             std::string_view::npos;
}

std::string WhyNotWritten(const std::error_code& code) {
  if (code == std::errc::no_space_on_device) return Tr("the disk is full");
#ifndef _WIN32
  if (code == std::error_code(EDQUOT, std::generic_category())) {
    return Tr("the disk is full");
  }
#endif
  if (code == std::errc::permission_denied ||
      code == std::errc::operation_not_permitted ||
      code == std::errc::read_only_file_system) {
    return Tr("its folder cannot be written to");
  }
  if (code == std::errc::no_such_file_or_directory) {
    return Tr("its folder is not there");
  }
  if (code == std::errc::is_a_directory) {
    return Tr("a folder has its name");
  }
  return code.message();
}

// What a stream says of its last failure.
std::error_code LastError() {
  return {errno != 0 ? errno : EIO, std::generic_category()};
}

// Those that GuardFolder() keeps.
struct Guarded {
  std::mutex mutex;
  std::vector<std::filesystem::path> folders;
};

Guarded& GuardedFolders() {
  static Guarded guarded;
  return guarded;
}

std::filesystem::path Whole(const std::filesystem::path& path) {
  auto whole = std::filesystem::absolute(path).lexically_normal();
  // `notes/` would have an empty last part.
  if (!whole.has_filename()) whole = whole.parent_path();
  return whole;
}

bool IsWithin(const std::filesystem::path& path,
              const std::filesystem::path& root) {
  const auto [end, ignored] =
      std::mismatch(root.begin(), root.end(), path.begin(), path.end());
  return end == root.end();
}

void Write(const std::filesystem::path& destination, std::string_view bytes,
           std::optional<std::int64_t> changed) {
  CreateFolders(destination.parent_path());
  const TemporaryDirectory temporary(destination.parent_path());
  const auto source = temporary.Path() / "note";
  errno = 0;
  std::ofstream output(source, std::ios::binary | std::ios::trunc);
  if (!output) throw WriteError(destination, LastError());
  output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  output.close();
  if (!output) throw WriteError(destination, LastError());
  if (changed) SetChangedAt(source, *changed);
  FlushFile(source);
  ReplaceFile(source, destination);
}

}  // namespace

WriteError::WriteError(const std::filesystem::path& file, std::error_code code)
    : filesystem_error("", file, code), why_(WhyNotWritten(code)) {}

void GuardFolder(const std::filesystem::path& root) {
  auto whole = Whole(root);
  auto& guarded = GuardedFolders();
  const std::lock_guard lock(guarded.mutex);
  if (std::find(guarded.folders.begin(), guarded.folders.end(), whole) ==
      guarded.folders.end()) {
    guarded.folders.push_back(std::move(whole));
  }
}

void ReleaseFolder(const std::filesystem::path& root) {
  auto& guarded = GuardedFolders();
  const std::lock_guard lock(guarded.mutex);
  std::erase(guarded.folders, Whole(root));
}

bool IsGone(const std::filesystem::path& root) {
  std::error_code error;
  if (!std::filesystem::is_directory(root, error)) return true;
  // One that cannot be read is there.
  return std::filesystem::is_empty(root, error) && !error;
}

void CreateFolders(const std::filesystem::path& folder) {
  const auto whole = Whole(folder);
  {
    auto& guarded = GuardedFolders();
    const std::lock_guard lock(guarded.mutex);
    for (const auto& root : guarded.folders) {
      if (IsWithin(whole, root) && IsGone(root)) {
        throw WriteError(
            root, std::make_error_code(std::errc::no_such_file_or_directory));
      }
    }
  }
  std::error_code error;
  std::filesystem::create_directories(folder, error);
  if (error) throw WriteError(folder, error);
}

std::string NotSaved(std::string_view id, std::string_view why) {
  return Tr("{0} is not saved: {1}. Trying again…",
            id.substr(id.find_last_of('/') + 1), why);
}

bool AllowedOnWindows(std::string_view path) {
  while (true) {
    const auto end = path.find('/');
    const auto part = path.substr(0, end);
    if (part.find_first_of("<>:\"|?*") != std::string_view::npos ||
        part.ends_with('.') || part.ends_with(' ')) {
      return false;
    }
    // Also with an extension, and with spaces before it.
    std::string name(part.substr(0, part.find('.')));
    name.resize(name.find_last_not_of(' ') + 1);
    std::transform(name.begin(), name.end(), name.begin(), [](char c) {
      return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    });
    for (const auto* device :
         {"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"}) {
      if (name == device) return false;
    }
    if (name.starts_with("COM") || name.starts_with("LPT")) {
      const auto number = std::string_view(name).substr(3);
      if ((number.size() == 1 && number[0] >= '0' && number[0] <= '9') ||
          number == "\u00b9" || number == "\u00b2" || number == "\u00b3") {
        return false;
      }
    }
    if (IsShortName(part)) return false;
    if (end == std::string_view::npos) return true;
    path.remove_prefix(end + 1);
  }
}

bool IsSafeRelativePath(std::string_view path) {
#ifdef _WIN32
  if (!AllowedOnWindows(path)) return false;
#endif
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

void WriteLines(const std::filesystem::path& path,
                const std::vector<std::string>& lines) {
  std::error_code ignored;
  try {
    CreateFolders(path.parent_path());
  } catch (const WriteError&) {
    return;
  }
  auto draft = path;
  draft += ".new";
  {
    std::ofstream output(draft, std::ios::binary | std::ios::trunc);
    for (const auto& line : lines) output << line << '\n';
    if (!output.flush()) return;
  }
  std::filesystem::rename(draft, path, ignored);
}

std::optional<std::int64_t> ChangedAt(const std::filesystem::path& file) {
  std::error_code error;
  const auto written = std::filesystem::last_write_time(file, error);
  if (error) return std::nullopt;
  return std::chrono::floor<std::chrono::milliseconds>(
             std::chrono::file_clock::to_sys(written))
      .time_since_epoch()
      .count();
}

void SetChangedAt(const std::filesystem::path& file, std::int64_t changed) {
  using std::chrono::milliseconds;
  const auto now =
      std::chrono::floor<milliseconds>(std::chrono::system_clock::now())
          .time_since_epoch()
          .count();
  if (changed <= 0 || changed > now) return;
  std::error_code ignored;
  std::filesystem::last_write_time(
      file,
      std::chrono::time_point_cast<std::filesystem::file_time_type::duration>(
          std::chrono::file_clock::from_sys(
              std::chrono::sys_time<milliseconds>(milliseconds(changed)))),
      ignored);
}

void FlushFile(const std::filesystem::path& file) {
#ifdef _WIN32
  const HANDLE handle =
      CreateFileW(file.c_str(), GENERIC_WRITE,
                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  bool flushed = handle != INVALID_HANDLE_VALUE;
  flushed = flushed && FlushFileBuffers(handle) != 0;
  const DWORD error = flushed ? ERROR_SUCCESS : GetLastError();
  if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
  if (flushed || error == ERROR_INVALID_FUNCTION ||
      error == ERROR_NOT_SUPPORTED) {
    return;
  }
  const std::error_code code(static_cast<int>(error), std::system_category());
#else
  const int opened = open(file.c_str(), O_RDONLY | O_CLOEXEC);
  const bool flushed = opened >= 0 && fsync(opened) == 0;
  const std::error_code code(errno, std::generic_category());
  if (opened >= 0) close(opened);
  if (flushed || code == std::errc::invalid_argument ||
      code == std::errc::not_supported) {
    return;
  }
#endif
  throw std::filesystem::filesystem_error("", file, code);
}

void WriteFileAtomically(const std::filesystem::path& destination,
                         std::string_view bytes,
                         std::optional<std::int64_t> changed) {
  try {
    Write(destination, bytes, changed);
  } catch (const WriteError&) {
    throw;
  } catch (const std::filesystem::filesystem_error& error) {
    throw WriteError(destination, error.code());
  }
}

}  // namespace mandua
