#include "mandua/copy.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <limits>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "mandua/dates.h"
#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/notes_folder.h"

// The format is in https://pkware.cachefly.net/webdocs/casestudies/APPNOTE.TXT
namespace mandua {
namespace {

namespace fs = std::filesystem;

constexpr std::uint32_t kFileMark = 0x04034b50;
constexpr std::uint32_t kEntryMark = 0x02014b50;
constexpr std::uint32_t kEndMark = 0x06054b50;
constexpr std::uint32_t kLongEndMark = 0x06064b50;
constexpr std::uint32_t kLongPlaceMark = 0x07064b50;
constexpr std::uint16_t kUtf8 = 1U << 11U;
constexpr std::uint32_t kMost32 = std::numeric_limits<std::uint32_t>::max();
constexpr std::uint16_t kMost16 = std::numeric_limits<std::uint16_t>::max();
constexpr std::size_t kFileHead = 30;
constexpr std::size_t kEntryHead = 46;
constexpr std::size_t kEndHead = 22;
constexpr std::size_t kLongEndHead = 56;
constexpr std::size_t kLongPlaceHead = 20;
constexpr std::size_t kBlock = std::size_t{1} << 16U;
constexpr const char* kExtension = ".zip";

class Checksum {
 public:
  void Add(std::string_view bytes) {
    static const auto table = [] {
      std::array<std::uint32_t, 256> made{};
      for (std::uint32_t n = 0; n < made.size(); ++n) {
        std::uint32_t c = n;
        for (int bit = 0; bit < 8; ++bit) {
          c = (c & 1U) != 0 ? 0xEDB88320U ^ (c >> 1U) : c >> 1U;
        }
        made.at(n) = c;
      }
      return made;
    }();
    for (const char byte : bytes) {
      const auto at = (value_ ^ static_cast<unsigned char>(byte)) & 0xFFU;
      value_ = table.at(at) ^ (value_ >> 8U);
    }
  }
  [[nodiscard]] std::uint32_t Value() const { return ~value_; }

 private:
  std::uint32_t value_ = kMost32;
};

// Numbers go with the smallest byte first.
template <typename Number>
void Put(std::string& to, Number value) {
  for (std::size_t i = 0; i < sizeof(Number); ++i) {
    to += static_cast<char>((value >> (8 * i)) & 0xFFU);
  }
}

template <typename Number>
Number Get(std::string_view from, std::size_t at) {
  std::uint64_t value = 0;
  for (std::size_t i = 0; i < sizeof(Number); ++i) {
    value |= std::uint64_t{static_cast<unsigned char>(from.at(at + i))}
             << (8 * i);
  }
  return static_cast<Number>(value);
}

struct Entry {
  std::string path;
  std::uint32_t check = 0;
  std::uint32_t size = 0;
  std::uint64_t place = 0;
  std::uint32_t changed = 0;
};

// The hour and the day on the clock, as the format has them.
std::uint32_t Changed(const fs::path& file) {
  const auto written = ChangedAt(file);
  const std::time_t seconds =
      written ? static_cast<std::time_t>(*written / 1000) : std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &seconds);
#else
  localtime_r(&seconds, &local);
#endif
  const auto of = [](int value) {
    return static_cast<std::uint32_t>(value);
  };
  if (local.tm_year < 80) return (1U << 21U) | (1U << 16U);
  return (of(local.tm_year - 80) << 25U) | (of(local.tm_mon + 1) << 21U) |
         (of(local.tm_mday) << 16U) | (of(local.tm_hour) << 11U) |
         (of(local.tm_min) << 5U) | (of(local.tm_sec) / 2);
}

// The same the other way round, in milliseconds. It is ignored if it is wrong.
std::int64_t DateOf(std::uint32_t changed) {
  const auto part = [changed](unsigned from, unsigned bits) {
    return static_cast<int>((changed >> from) & ((1U << bits) - 1U));
  };
  std::tm local{};
  local.tm_year = part(25, 7) + 80;
  local.tm_mon = part(21, 4) - 1;
  local.tm_mday = part(16, 5);
  local.tm_hour = part(11, 5);
  local.tm_min = part(5, 6);
  local.tm_sec = part(0, 5) * 2;
  local.tm_isdst = -1;
  return static_cast<std::int64_t>(std::mktime(&local)) * 1000;
}

// What both heads of a file have in common.
void PutFacts(std::string& to, const Entry& entry) {
  Put(to, kUtf8);
  Put(to, std::uint16_t{0});  // Not compressed.
  Put(to, entry.changed);
  Put(to, entry.check);
  Put(to, entry.size);
  Put(to, entry.size);
  Put(to, static_cast<std::uint16_t>(entry.path.size()));
}

std::string FileHead(const Entry& entry) {
  std::string head;
  Put(head, kFileMark);
  Put(head, std::uint16_t{20});
  PutFacts(head, entry);
  Put(head, std::uint16_t{0});
  return head + entry.path;
}

std::string EntryHead(const Entry& entry) {
  const bool far = entry.place >= kMost32;
  std::string head;
  Put(head, kEntryMark);
  Put(head, std::uint16_t{45});
  Put(head, std::uint16_t{45});
  PutFacts(head, entry);
  Put(head, static_cast<std::uint16_t>(far ? 12 : 0));
  Put(head, std::uint16_t{0});  // No comment.
  Put(head, std::uint16_t{0});  // The first and only disk.
  Put(head, std::uint16_t{0});
  Put(head, std::uint32_t{0});
  Put(head, far ? kMost32 : static_cast<std::uint32_t>(entry.place));
  head += entry.path;
  if (far) {
    Put(head, std::uint16_t{1});
    Put(head, std::uint16_t{8});
    Put(head, entry.place);
  }
  return head;
}

std::string End(std::uint64_t count, std::uint64_t place, std::uint64_t size) {
  std::string end;
  if (count >= kMost16 || place >= kMost32 || size >= kMost32) {
    Put(end, kLongEndMark);
    Put(end, std::uint64_t{kLongEndHead - 12});
    Put(end, std::uint16_t{45});
    Put(end, std::uint16_t{45});
    Put(end, std::uint32_t{0});
    Put(end, std::uint32_t{0});
    Put(end, count);
    Put(end, count);
    Put(end, size);
    Put(end, place);
    Put(end, kLongPlaceMark);
    Put(end, std::uint32_t{0});
    Put(end, place + size);
    Put(end, std::uint32_t{1});
  }
  const auto few =
      static_cast<std::uint16_t>(std::min<std::uint64_t>(count, kMost16));
  Put(end, kEndMark);
  Put(end, std::uint16_t{0});
  Put(end, std::uint16_t{0});
  Put(end, few);
  Put(end, few);
  Put(end, static_cast<std::uint32_t>(std::min<std::uint64_t>(size, kMost32)));
  Put(end, static_cast<std::uint32_t>(std::min<std::uint64_t>(place, kMost32)));
  Put(end, std::uint16_t{0});
  return end;
}

std::vector<std::string> FilesOf(const fs::path& root) {
  std::vector<std::string> paths;
  fs::recursive_directory_iterator entries(root);
  for (auto at = begin(entries); at != end(entries); ++at) {
    const auto type = at->symlink_status().type();
    if (at->path().filename().native().front() == '.') {
      if (type == fs::file_type::directory) at.disable_recursion_pending();
      continue;
    }
    if (type != fs::file_type::regular) continue;
    const auto utf8 = at->path().lexically_relative(root).generic_u8string();
    std::string path(utf8.begin(), utf8.end());
    if (IsSafeRelativePath(path)) paths.push_back(std::move(path));
  }
  std::sort(paths.begin(), paths.end());
  return paths;
}

bool IsNote(std::string_view path) {
  return path.ends_with(".md");
}

[[noreturn]] void CannotRead(std::string_view path) {
  throw std::runtime_error(Tr("Cannot read {0}", path));
}

// Removes what was written unless all of it was.
class Unfinished {
 public:
  explicit Unfinished(fs::path file) : file_(std::move(file)) {}
  Unfinished(const Unfinished&) = delete;
  Unfinished& operator=(const Unfinished&) = delete;
  ~Unfinished() {
    std::error_code ignored;
    fs::remove(file_, ignored);
  }

 private:
  fs::path file_;
};

void Append(std::ofstream& to, std::string_view bytes) {
  to.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

// Copies a file block by block, as a video may not fit in memory. Its size and
// checksum are known at the end, and are written over its head.
void Add(std::ofstream& to, const fs::path& source, Entry& entry) {
  std::ifstream from(source, std::ios::binary);
  if (!from) CannotRead(entry.path);
  entry.changed = Changed(source);
  Append(to, FileHead(entry));
  Checksum check;
  std::uint64_t size = 0;
  std::string block(kBlock, '\0');
  while (from) {
    from.read(block.data(), static_cast<std::streamsize>(block.size()));
    const std::string_view read(block.data(),
                                static_cast<std::size_t>(from.gcount()));
    check.Add(read);
    size += read.size();
    if (size >= kMost32) {
      throw std::runtime_error(Tr("{0} is too large for a copy", entry.path));
    }
    Append(to, read);
  }
  if (!from.eof()) CannotRead(entry.path);
  entry.check = check.Value();
  entry.size = static_cast<std::uint32_t>(size);
  const auto end = to.tellp();
  to.seekp(static_cast<std::streamoff>(entry.place));
  Append(to, FileHead(entry));
  to.seekp(end);
}

[[noreturn]] void NotACopy() {
  throw std::runtime_error(Tr("This is not a copy made by Mandu'a"));
}

[[noreturn]] void Damaged() {
  throw std::runtime_error(
      Tr("The copy is damaged, so nothing was brought back"));
}

class Reader {
 public:
  explicit Reader(const fs::path& file) : in_(file, std::ios::binary) {
    in_.seekg(0, std::ios::end);
    const auto end = in_.tellg();
    if (!in_ || end < 0) CannotRead(ShortPath(file));
    size_ = static_cast<std::uint64_t>(end);
    ReadEntries();
  }

  [[nodiscard]] const std::vector<Entry>& Entries() const { return entries_; }

  // Gives the contents to a function, block by block.
  template <typename Take>
  void Read(const Entry& entry, const Take& take) {
    const auto head = At(entry.place, kFileHead);
    if (Get<std::uint32_t>(head, 0) != kFileMark) Damaged();
    std::uint64_t place = entry.place + kFileHead +
                          Get<std::uint16_t>(head, 26) +
                          Get<std::uint16_t>(head, 28);
    Checksum check;
    for (std::uint64_t left = entry.size; left > 0;) {
      const auto block =
          At(place,
             static_cast<std::size_t>(std::min<std::uint64_t>(left, kBlock)));
      check.Add(block);
      take(std::string_view(block));
      place += block.size();
      left -= block.size();
    }
    if (check.Value() != entry.check) Damaged();
  }

 private:
  std::string At(std::uint64_t place, std::size_t size) {
    if (place > size_ || size > size_ - place) Damaged();
    std::string bytes(size, '\0');
    in_.clear();
    in_.seekg(static_cast<std::streamoff>(place));
    in_.read(bytes.data(), static_cast<std::streamsize>(size));
    if (!in_) Damaged();
    return bytes;
  }

  void ReadEntries() {
    if (size_ < kEndHead) NotACopy();
    // Those of others may end with a comment.
    const auto tail_size = static_cast<std::size_t>(
        std::min<std::uint64_t>(size_, kEndHead + kMost16));
    const auto tail = At(size_ - tail_size, tail_size);
    std::string mark;
    Put(mark, kEndMark);
    const auto found = tail.rfind(mark);
    if (found == std::string::npos || tail.size() - found < kEndHead) {
      NotACopy();
    }
    std::uint64_t count = Get<std::uint16_t>(tail, found + 10);
    std::uint64_t size = Get<std::uint32_t>(tail, found + 12);
    std::uint64_t place = Get<std::uint32_t>(tail, found + 16);
    const auto end = size_ - tail_size + found;
    if (count == kMost16 || size == kMost32 || place == kMost32) {
      if (end < kLongPlaceHead) Damaged();
      const auto where = At(end - kLongPlaceHead, kLongPlaceHead);
      if (Get<std::uint32_t>(where, 0) != kLongPlaceMark) Damaged();
      const auto all = At(Get<std::uint64_t>(where, 8), kLongEndHead);
      if (Get<std::uint32_t>(all, 0) != kLongEndMark) Damaged();
      count = Get<std::uint64_t>(all, 32);
      size = Get<std::uint64_t>(all, 40);
      place = Get<std::uint64_t>(all, 48);
    }
    if (size > size_ || count > size / kEntryHead) Damaged();
    const auto list = At(place, static_cast<std::size_t>(size));
    std::size_t at = 0;
    std::set<std::string> seen;
    for (std::uint64_t i = 0; i < count; ++i) at = ReadEntry(list, at, seen);
  }

  std::size_t ReadEntry(const std::string& list, std::size_t at,
                        std::set<std::string>& seen) {
    if (list.size() - at < kEntryHead ||
        Get<std::uint32_t>(list, at) != kEntryMark) {
      Damaged();
    }
    const auto name = Get<std::uint16_t>(list, at + 28);
    const auto extra = Get<std::uint16_t>(list, at + 30);
    const std::size_t next =
        at + kEntryHead + name + extra + Get<std::uint16_t>(list, at + 32);
    if (next > list.size()) Damaged();
    Entry entry;
    entry.path = list.substr(at + kEntryHead, name);
    entry.changed = Get<std::uint32_t>(list, at + 12);
    entry.check = Get<std::uint32_t>(list, at + 16);
    entry.size = Get<std::uint32_t>(list, at + 24);
    entry.place = Get<std::uint32_t>(list, at + 42);
    // Folders, which files bring along.
    if (entry.path.ends_with('/')) return next;
    const bool plain = Get<std::uint16_t>(list, at + 10) == 0 &&
                       (Get<std::uint16_t>(list, at + 8) & 1U) == 0 &&
                       Get<std::uint32_t>(list, at + 20) == entry.size;
#ifdef _WIN32
    if (plain && !AllowedOnWindows(entry.path)) {
      throw std::runtime_error(
          Tr("{0}: Windows does not allow this name", entry.path));
    }
#endif
    if (!plain || entry.size == kMost32 || !IsSafeRelativePath(entry.path)) {
      NotACopy();
    }
    if (!seen.insert(entry.path).second) Damaged();
    if (entry.place == kMost32) {
      const auto from = at + kEntryHead + name;
      if (extra < 12 || Get<std::uint16_t>(list, from) != 1) Damaged();
      entry.place = Get<std::uint64_t>(list, from + 4);
    }
    entries_.push_back(std::move(entry));
    return next;
  }

  std::ifstream in_;
  std::uint64_t size_ = 0;
  std::vector<Entry> entries_;
};

// Whether a place is taken, also by what is not a file.
bool Taken(const fs::path& file) {
  std::error_code ignored;
  return fs::exists(fs::symlink_status(file, ignored));
}

bool Same(Reader& reader, const Entry& entry, const fs::path& file) {
  std::error_code ignored;
  if (!fs::is_regular_file(fs::symlink_status(file, ignored)) ||
      fs::file_size(file, ignored) != entry.size) {
    return false;
  }
  std::ifstream in(file, std::ios::binary);
  bool same = true;
  std::string there;
  reader.Read(entry, [&](std::string_view block) {
    if (!same) return;
    there.resize(block.size());
    in.read(there.data(), static_cast<std::streamsize>(there.size()));
    same = static_cast<bool>(in) && there == block;
  });
  return same;
}

// A link to a folder may lead out of the notes.
void CheckFolders(const fs::path& root, const std::string& path) {
  for (auto end = path.find('/'); end != std::string::npos;
       end = path.find('/', end + 1)) {
    const auto folder = root / PathFromUtf8(path.substr(0, end));
    std::error_code ignored;
    if (Taken(folder) &&
        !fs::is_directory(fs::symlink_status(folder, ignored))) {
      throw std::runtime_error(
          Tr("{0} is not a folder here", path.substr(0, end)));
    }
  }
}

// Gives a file its name once it is on the disk.
void Finish(const fs::path& part, const fs::path& to, std::error_code& error) {
  try {
    FlushFile(part);
    fs::rename(part, to);
  } catch (const fs::filesystem_error& failure) {
    error = failure.code();
  }
}

void Extract(Reader& reader, const Entry& entry, const fs::path& to) {
  fs::create_directories(to.parent_path());
  auto part = to;
  part.replace_filename(".bringing-back.part");
  const Unfinished unfinished(part);
  std::ofstream out(part, std::ios::binary | std::ios::trunc);
  reader.Read(entry, [&out](std::string_view block) {
    Append(out, block);
  });
  out.close();
  SetChangedAt(part, DateOf(entry.changed));
  std::error_code error;
  if (out) Finish(part, to, error);
  if (!out || error) {
    throw std::runtime_error(Tr("Cannot write {0}", ShortPath(to)));
  }
}

}  // namespace

std::string Told(const Copied& copied, std::string_view file) {
  if (file.empty()) return Trn(copied.notes, "{0} note", "{0} notes");
  return Trn(copied.notes, "{0} note is now also in {1}",
             "{0} notes are now also in {1}", file);
}

std::string Told(const BroughtBack& brought) {
  if (brought.notes + brought.others == 0) {
    return Tr("Everything in the copy was here already");
  }
  auto told =
      brought.notes > 0
          ? Trn(brought.notes, "{0} note is back", "{0} notes are back")
          : Trn(brought.others, "{0} file is back", "{0} files are back");
  if (brought.beside > 0) {
    told += Tr(", {0} beside yours", brought.beside);
  }
  return told;
}

fs::path UsualCopyPath() {
  return CopyPathOf(ShortPath(ExportFolder()));
}

fs::path CopyPathOf(std::string_view typed) {
  auto path = TypedPath(typed);
  std::error_code ignored;
  if (!path.has_filename() || fs::is_directory(path, ignored)) {
    return path /
           PathFromUtf8(Tr("Notes {0}", WriteDay(Now().day)) + kExtension);
  }
  if (path.extension() != kExtension) path += kExtension;
  return path;
}

Copied SaveCopy(const fs::path& root, const fs::path& file) {
  std::error_code error;
  const auto folder = fs::weakly_canonical(file.parent_path(), error);
  if (error || !fs::is_directory(folder)) {
    throw std::runtime_error(
        Tr("There is no folder {0}", ShortPath(file.parent_path())));
  }
  const auto inside = folder.lexically_relative(fs::canonical(root));
  if (!inside.empty() && *inside.begin() != "..") {
    throw std::runtime_error(
        Tr("Choose a place outside your notes, or the copy would be one more "
           "of their files"));
  }
  auto part = file;
  part += ".part";
  const Unfinished unfinished(part);
  std::ofstream out(part, std::ios::binary | std::ios::trunc);
  const auto check = [&] {
    if (!out) {
      throw std::runtime_error(Tr("Cannot write {0}", ShortPath(file)));
    }
  };
  check();
  Copied copied;
  std::vector<Entry> entries;
  for (const auto& path : FilesOf(root)) {
    Entry entry;
    entry.path = path;
    entry.place = static_cast<std::uint64_t>(out.tellp());
    Add(out, root / PathFromUtf8(path), entry);
    check();
    ++(IsNote(path) ? copied.notes : copied.others);
    entries.push_back(std::move(entry));
  }
  const auto place = static_cast<std::uint64_t>(out.tellp());
  for (const auto& entry : entries) Append(out, EntryHead(entry));
  const auto size = static_cast<std::uint64_t>(out.tellp()) - place;
  Append(out, End(entries.size(), place, size));
  out.close();
  check();
  Finish(part, file, error);
  if (error) throw std::runtime_error(Tr("Cannot write {0}", ShortPath(file)));
  return copied;
}

BroughtBack BringBackCopy(const fs::path& root, const fs::path& file) {
  Reader reader(file);
  // All of it, before anything is written.
  for (const auto& entry : reader.Entries()) {
    CheckFolders(root, entry.path);
    reader.Read(entry, [](std::string_view) {});
  }
  const std::lock_guard lock(FilesMutex());
  BroughtBack brought;
  for (const auto& entry : reader.Entries()) {
    const auto dot = entry.path.rfind('.');
    const auto slash = entry.path.rfind('/');
    const auto end =
        dot == std::string::npos || (slash != std::string::npos && dot < slash)
            ? entry.path.size()
            : dot;
    const auto base = Tr("{0} copy", entry.path.substr(0, end));
    auto place = root / PathFromUtf8(entry.path);
    bool there = false;
    bool beside = false;
    for (int n = 1; Taken(place); ++n) {
      there = Same(reader, entry, place);
      if (there) break;
      beside = true;
      place =
          root / PathFromUtf8(base + (n > 1 ? " " + std::to_string(n) : "") +
                              entry.path.substr(end));
    }
    if (there) {
      ++brought.same;
      continue;
    }
    Extract(reader, entry, place);
    ++(IsNote(entry.path) ? brought.notes : brought.others);
    if (beside) ++brought.beside;
  }
  return brought;
}

}  // namespace mandua
