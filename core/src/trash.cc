#include "mandua/trash.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <stdexcept>
#include <system_error>

#include "mandua/files.h"
#include "mandua/language.h"

namespace mandua {
namespace {

namespace fs = std::filesystem;

constexpr const char* kTrash = ".trash";
constexpr const char* kAbout = "about";
constexpr const char* kFiles = "files";
// Where earlier versions noted what was where.
constexpr const char* kOldRecord = ".mandua/trashed";
constexpr std::string_view kNote = ".md";
// As in 20261226-180203-123456-k3f9: the time, to sort by, and four letters.
constexpr std::string_view kForm = "00000000-000000-000000-****";

bool IsDigit(char c) {
  return c >= '0' && c <= '9';
}

bool IsIdentifier(std::string_view name) {
  if (name.size() != kForm.size()) return false;
  for (std::size_t i = 0; i < name.size(); ++i) {
    const bool letter = name[i] >= 'a' && name[i] <= 'z';
    if (kForm[i] == '-'   ? name[i] != '-'
        : kForm[i] == '0' ? !IsDigit(name[i])
                          : !letter && !IsDigit(name[i])) {
      return false;
    }
  }
  return true;
}

std::string Digits(std::uint64_t number, int width) {
  std::array<char, 24> text{};
  std::snprintf(text.data(), text.size(), "%0*llu", width,
                static_cast<unsigned long long>(number));
  return text.data();
}

std::string Ending() {
  constexpr std::string_view letters = "abcdefghijklmnopqrstuvwxyz0123456789";
  std::random_device random;
  std::string ending = "-";
  for (int i = 0; i < 4; ++i) ending += letters[random() % letters.size()];
  return ending;
}

// The present, as identifiers begin.
std::string Now() {
  using std::chrono::floor;
  const auto now =
      floor<std::chrono::microseconds>(std::chrono::system_clock::now());
  const auto day = floor<std::chrono::days>(now);
  const std::chrono::year_month_day date(day);
  const std::chrono::hh_mm_ss time(now - day);
  return Digits(static_cast<std::uint64_t>(static_cast<int>(date.year())), 4) +
         Digits(static_cast<unsigned>(date.month()), 2) +
         Digits(static_cast<unsigned>(date.day()), 2) + '-' +
         Digits(static_cast<std::uint64_t>(time.hours().count()), 2) +
         Digits(static_cast<std::uint64_t>(time.minutes().count()), 2) +
         Digits(static_cast<std::uint64_t>(time.seconds().count()), 2) + '-' +
         Digits(static_cast<std::uint64_t>(time.subseconds().count()), 6);
}

// When an identifier says, unless the clock was wrong or it was not known.
std::optional<std::chrono::sys_seconds> TimeOf(std::string_view id) {
  const auto number = [&](std::size_t from, std::size_t size) {
    int value = 0;
    for (const char c : id.substr(from, size)) value = value * 10 + (c - '0');
    return value;
  };
  const std::chrono::year_month_day date(
      std::chrono::year(number(0, 4)),
      std::chrono::month(static_cast<unsigned>(number(4, 2))),
      std::chrono::day(static_cast<unsigned>(number(6, 2))));
  if (!date.ok() || date.year() < std::chrono::year(2026)) return std::nullopt;
  return std::chrono::sys_days(date) + std::chrono::hours(number(9, 2)) +
         std::chrono::minutes(number(11, 2)) +
         std::chrono::seconds(number(13, 2));
}

std::string Utf8(const fs::path& path) {
  const auto text = path.generic_u8string();
  return {text.begin(), text.end()};
}

// Whether nothing on the way to a path is a link to elsewhere.
bool IsInside(const fs::path& base, const fs::path& relative) {
  fs::path place = base;
  for (const auto& part : relative.parent_path()) {
    place /= part;
    std::error_code error;
    if (fs::is_symlink(fs::symlink_status(place, error))) return false;
  }
  return true;
}

// Makes the folder of a deletion, telling first what it will hold.
std::string Begin(const fs::path& root, const std::string& time,
                  const Trashed& thing) {
  fs::create_directories(root / kTrash);
  std::string id = time + Ending();
  while (!fs::create_directory(root / kTrash / id)) id = time + Ending();
  std::string about = "path\t" + thing.path + '\n';
  if (thing.folder) about += "folder\n";
  if (thing.elsewhere) about += "elsewhere\n";
  if (!TimeOf(id)) about += "seen\t" + Now() + '\n';
  WriteFileAtomically(root / kTrash / id / kAbout, about);
  return id;
}

// Moves something into a folder of its own in the trash.
std::string Put(const fs::path& root, const fs::path& source,
                const std::string& time, const Trashed& thing) {
  const std::string id = Begin(root, time, thing);
  const auto entry = root / kTrash / id;
  try {
    const auto destination = entry / kFiles / PathFromUtf8(thing.path);
    fs::create_directories(destination.parent_path());
    fs::rename(source, destination);
  } catch (...) {
    // It did not move, so there is nothing else in there.
    std::error_code error;
    fs::remove_all(entry, error);
    throw;
  }
  return id;
}

// What a deletion without its record holds: a lone file, or the first folder
// with something other than one folder.
std::optional<Trashed> Guess(const fs::path& files) {
  fs::path place = files;
  while (true) {
    std::error_code error;
    std::vector<fs::directory_entry> inside;
    for (fs::directory_iterator it(place, error), end; !error && it != end;
         it.increment(error)) {
      inside.push_back(*it);
    }
    if (error) return std::nullopt;
    const bool one = inside.size() == 1 && !inside[0].is_symlink(error);
    if (one && inside[0].is_directory(error)) {
      place = inside[0].path();
      continue;
    }
    Trashed thing;
    thing.folder = !(one && inside[0].is_regular_file(error));
    if (!thing.folder) place = inside[0].path();
    if (place == files) return std::nullopt;
    thing.path = Utf8(place.lexically_relative(files));
    return thing;
  }
}

// What a deletion holds, if it is whole.
std::optional<Trashed> Find(const fs::path& root, std::string_view id) {
  if (!IsIdentifier(id)) return std::nullopt;
  const auto entry = root / kTrash / fs::path(id);
  std::error_code error;
  if (!fs::is_directory(fs::symlink_status(entry / kFiles, error))) {
    return std::nullopt;
  }
  Trashed thing;
  for (const std::string& line : ReadLines(entry / kAbout)) {
    if (line.starts_with("path\t")) thing.path = line.substr(5);
    if (line == "folder") thing.folder = true;
    if (line == "elsewhere") thing.elsewhere = true;
  }
  const auto is_there = [&] {
    if (!IsSafeRelativePath(thing.path)) return false;
    const auto path = PathFromUtf8(thing.path);
    if (!IsInside(entry / kFiles, path)) return false;
    const auto status = fs::symlink_status(entry / kFiles / path, error);
    return thing.folder ? fs::is_directory(status)
                        : fs::is_regular_file(status);
  };
  if (!is_there()) {
    const auto guess = Guess(entry / kFiles);
    if (!guess) return std::nullopt;
    thing.path = guess->path;
    thing.folder = guess->folder;
    if (!is_there()) return std::nullopt;
  }
  thing.id = id;
  thing.deleted = TimeOf(id);
  return thing;
}

// Gives each thing left by an earlier version a deletion of its own. Whatever
// cannot be moved, or is hidden, stays as it is.
void TakeInOld(const fs::path& root) {
  const auto trash = root / kTrash;
  std::error_code error;
  std::vector<fs::path> loose;
  for (fs::directory_iterator it(trash, error), end; !error && it != end;
       it.increment(error)) {
    const auto name = Utf8(it->path().filename());
    if (!name.starts_with('.') && !IsIdentifier(name)) {
      loose.push_back(it->path());
    }
  }
  if (loose.empty()) return;
  // Before all with a known time, and in their order.
  std::uint64_t order = 999'999'999'999;
  const auto take = [&](const fs::path& source, const Trashed& thing) {
    const std::string number = Digits(order--, 12);
    try {
      Put(root, source,
          "00000000-" + number.substr(0, 6) + '-' + number.substr(6), thing);
    } catch (const std::runtime_error&) {
      return;
    }
  };
  for (const std::string& line : ReadLines(root / kOldRecord)) {
    const auto tab = line.find('\t');
    if (tab == std::string::npos) continue;
    const std::string place = line.substr(0, tab);
    Trashed thing;
    thing.path = line.substr(tab + 1);
    thing.folder = thing.path.ends_with('/');
    if (thing.folder) {
      thing.path.pop_back();
    } else if (!thing.path.ends_with(kNote)) {
      continue;
    }
    if (!IsSafeRelativePath(place) || !IsSafeRelativePath(thing.path)) continue;
    const auto relative = PathFromUtf8(place);
    if (!IsInside(trash, relative)) continue;
    const auto status = fs::symlink_status(trash / relative, error);
    if (thing.folder ? fs::is_directory(status) : fs::is_regular_file(status)) {
      take(trash / relative, thing);
    }
  }
  for (const auto& path : loose) {
    std::vector<fs::path> files;
    std::vector<fs::path> folders;
    const auto sort_out = [&](const fs::path& found) {
      const auto status = fs::symlink_status(found, error);
      if (fs::is_regular_file(status)) files.push_back(found);
      if (fs::is_directory(status)) folders.push_back(found);
    };
    sort_out(path);
    if (!folders.empty()) {
      for (fs::recursive_directory_iterator it(path, error), end;
           !error && it != end; it.increment(error)) {
        sort_out(it->path());
      }
    }
    for (const auto& file : files) {
      Trashed thing;
      thing.path = Utf8(file.lexically_relative(trash));
      if (IsSafeRelativePath(thing.path)) take(file, thing);
    }
    // Only those left empty go.
    for (auto it = folders.rbegin(); it != folders.rend(); ++it) {
      fs::remove(*it, error);
    }
  }
  fs::remove(root / kOldRecord, error);
}

std::string ReadAll(const fs::path& file) {
  std::ifstream stream(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(stream), {}};
}

bool AreSame(const fs::path& a, const fs::path& b) {
  std::error_code error;
  if (!fs::is_regular_file(fs::symlink_status(b, error))) return false;
  const auto size = fs::file_size(a, error);
  if (error || fs::file_size(b, error) != size || error) return false;
  return ReadAll(a) == ReadAll(b);
}

// Hides a deletion at once and then erases it, so that no half is ever seen.
bool Erase(const fs::path& root, std::string_view id) {
  const auto doomed = root / kTrash / (".erasing-" + std::string(id));
  std::error_code error;
  fs::rename(root / kTrash / fs::path(id), doomed, error);
  if (error == std::errc::no_such_file_or_directory) return false;
  if (error) throw fs::filesystem_error(kTrash, error);
  fs::remove_all(doomed, error);
  return true;
}

}  // namespace

std::string MoveToTrash(const fs::path& root, std::string_view path,
                        bool elsewhere) {
  const auto source = root / PathFromUtf8(path);
  Trashed thing;
  thing.path = path;
  thing.folder = fs::is_directory(fs::symlink_status(source));
  thing.elsewhere = elsewhere;
  return Put(root, source, Now(), thing);
}

std::vector<Trashed> ListTrash(const fs::path& root) {
  TakeInOld(root);
  std::vector<std::string> ids;
  std::error_code error;
  for (fs::directory_iterator it(root / kTrash, error), end;
       !error && it != end; it.increment(error)) {
    auto name = Utf8(it->path().filename());
    if (IsIdentifier(name)) ids.push_back(std::move(name));
  }
  std::sort(ids.rbegin(), ids.rend());
  std::vector<Trashed> result;
  for (const auto& id : ids) {
    if (auto thing = Find(root, id)) result.push_back(std::move(*thing));
  }
  return result;
}

bool HasTrash(const fs::path& root) {
  std::error_code error;
  for (fs::directory_iterator it(root / kTrash, error), end;
       !error && it != end; it.increment(error)) {
    if (!Utf8(it->path().filename()).starts_with('.')) return true;
  }
  return false;
}

std::optional<BackFromTrash> RestoreFromTrash(const fs::path& root,
                                              std::string_view id) {
  const auto thing = Find(root, id);
  if (!thing) return std::nullopt;
  const auto path = PathFromUtf8(thing->path);
  const auto source = root / kTrash / fs::path(id) / kFiles / path;
  if (!IsInside(root, path)) {
    throw std::runtime_error(Tr("{0}: a link leads elsewhere", thing->path));
  }
  if (!thing->folder && AreSame(source, root / path)) {
    Erase(root, id);
    return BackFromTrash{thing->path, false, true};
  }
  const std::string end =
      thing->folder ? "" : Utf8(path.filename().extension());
  const std::string name =
      thing->path.substr(0, thing->path.size() - end.size());
  std::string place = thing->path;
  for (int n = 2; fs::exists(fs::symlink_status(root / PathFromUtf8(place)));
       ++n) {
    place = name + "-" + std::to_string(n) + end;
  }
  const auto destination = root / PathFromUtf8(place);
  fs::create_directories(destination.parent_path());
  fs::rename(source, destination);
  // Only its record is left, unless somebody put something else there.
  std::error_code error;
  for (fs::recursive_directory_iterator
           it(root / kTrash / fs::path(id) / kFiles, error),
       end;
       it != end; it.increment(error)) {
    if (error || !it->is_directory(error) || it->is_symlink(error)) {
      return BackFromTrash{place, thing->folder, false};
    }
  }
  Erase(root, id);
  return BackFromTrash{place, thing->folder, false};
}

bool EraseFromTrash(const fs::path& root, std::string_view id) {
  return IsIdentifier(id) && Erase(root, id);
}

}  // namespace mandua
