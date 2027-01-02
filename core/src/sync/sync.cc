#include "mandua/sync/sync.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#include <time.h>
#endif

#include <algorithm>
#include <charconv>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <thread>
#include <utility>

#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/merge.h"
#include "mandua/sync/devices.h"
#include "mandua/trash.h"

#include "sqlite.h"
#include "sync/changes.h"
#include "sync/crypto.h"
#include "sync/self.h"
#include "sync/state.h"
#include "sync/versions.h"

namespace mandua::sync {
namespace {

namespace fs = std::filesystem;

// Empty means the file does not exist.
using Content = std::optional<std::string>;

// What decides which objects a device leaves out, besides the keys that it has.
// It changes when a later version of this program can have more of them.
constexpr const char* kLeavesOut = "2";
// The setting that says that every note was looked at for its date.
constexpr const char* kDated = "dated";
// Some file systems keep only every second one.
constexpr std::int64_t kSameDate = 2000;
// What a file system allows for a name, in bytes, is 255 almost everywhere.
constexpr std::size_t kLongestName = 240;

// Something on the server that has to stay as it is.
class LeftAlone : public std::runtime_error {
 public:
  explicit LeftAlone(const std::string& reason, std::string path = "")
      : std::runtime_error(reason), path_(std::move(path)) {}

  // Of the file, if it can be told.
  const std::string& Path() const { return path_; }

 private:
  std::string path_;
};

std::string TellDamaged() {
  return Tr(
      "A file on your always-on device is damaged. A device that has it will "
      "send it again.");
}

// Something on the server that nobody can read.
class Damaged : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// A file of this folder that cannot be read or written now.
class Unusable : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

enum class Kind { kMissing, kFile, kSkipped };

#ifdef _WIN32
// Whether a name is there written with the same capitals. Windows finds it also
// with others, and would mix two notes that differ only in that.
bool IsSpelled(const fs::path& at) {
  WIN32_FIND_DATAW found;
  const auto search = FindFirstFileW(at.c_str(), &found);
  if (search == INVALID_HANDLE_VALUE) return true;
  FindClose(search);
  return at.filename() == found.cFileName;
}

// Whether Windows can have a file there. It says of a path that is too long
// that nothing is there, which would be taken for a deletion.
bool Fits(const fs::path& at) {
  // Beside each file goes a directory with its draft, while it is written.
  constexpr std::size_t draft = 48;
  constexpr std::size_t longest_directory = 248;
  return at.native().size() < MAX_PATH &&
         at.parent_path().native().size() + draft < longest_directory;
}
#else
bool IsSpelled(const fs::path& /*at*/) {
  return true;
}

// Writing tells.
bool Fits(const fs::path& /*at*/) {
  return true;
}
#endif

// Looks at a path without following links, so that something unusual is never
// mistaken for a deletion or written through.
Kind Inspect(const fs::path& root, std::string_view path) {
  const fs::path relative = PathFromUtf8(path);
  fs::path at = root;
  if (!Fits(root / relative)) return Kind::kSkipped;
  for (const auto& part : relative.parent_path()) {
    at /= part;
    const auto status = fs::symlink_status(at);
    if (fs::is_symlink(status)) return Kind::kSkipped;
    if (!fs::is_directory(status) || !IsSpelled(at)) return Kind::kMissing;
  }
  const auto status = fs::symlink_status(root / relative);
  if (!fs::exists(status) || !IsSpelled(root / relative)) return Kind::kMissing;
  if (!fs::is_regular_file(status) ||
      fs::file_size(root / relative) > kMaxFileBytes) {
    return Kind::kSkipped;
  }
  return Kind::kFile;
}

// Whether another name that differs only in capitals is where a file would go.
bool IsTaken(const fs::path& root, std::string_view path) {
  auto at = root;
  for (const auto& part : PathFromUtf8(path)) {
    at /= part;
    if (!fs::exists(fs::symlink_status(at))) return false;
    if (!IsSpelled(at)) return true;
  }
  return false;
}

// Tells whether a file is the one seen before without reading it. Empty if it
// was written so recently that another write could leave the same times.
std::string Stamp(const fs::path& file) {
#ifdef _WIN32
  static_cast<void>(file);
  return {};
#else
  struct stat status{};
  if (lstat(file.c_str(), &status) != 0) return {};
  constexpr std::int64_t second = 1000000000;
  const auto nanoseconds = [](const timespec& time) {
    return static_cast<std::int64_t>(time.tv_sec) * second + time.tv_nsec;
  };
  timespec now{};
  clock_gettime(CLOCK_REALTIME, &now);
  const auto written = nanoseconds(status.st_mtim);
  const auto changed = nanoseconds(status.st_ctim);
  if (std::max(written, changed) > nanoseconds(now) - 2 * second) return {};
  return std::to_string(status.st_ino) + ":" + std::to_string(status.st_size) +
         ":" + std::to_string(written) + ":" + std::to_string(changed);
#endif
}

Content ReadFile(const fs::path& root, std::string_view path) {
  if (Inspect(root, path) != Kind::kFile) return std::nullopt;
  const auto file = root / PathFromUtf8(path);
  std::ifstream input(file, std::ios::binary);
  std::string bytes((std::istreambuf_iterator<char>(input)),
                    std::istreambuf_iterator<char>());
  if (!input || input.bad()) {
    throw Unusable(Tr("It cannot be read on this device."));
  }
  return bytes;
}

// The first ones, up to a number.
std::vector<std::string> LocalFiles(
    const fs::path& root,
    std::size_t most = std::numeric_limits<std::size_t>::max(),
    const std::function<void(const std::string&)>& too_large = {}) {
  std::vector<std::string> paths;
  fs::recursive_directory_iterator entries(root);
  for (auto at = begin(entries); at != end(entries); ++at) {
    if (at->path().filename().native().front() == '.') {
      if (at->is_directory()) at.disable_recursion_pending();
      continue;
    }
    if (!fs::is_regular_file(at->symlink_status())) continue;
    const auto utf8 = at->path().lexically_relative(root).generic_u8string();
    std::string path(utf8.begin(), utf8.end());
    if (!IsSafeRelativePath(path)) continue;
    if (Inspect(root, path) == Kind::kFile) {
      paths.push_back(std::move(path));
      if (paths.size() == most) break;
    } else if (std::error_code error;
               too_large && at->file_size(error) > kMaxFileBytes && !error) {
      too_large(path);
    }
  }
  return paths;
}

void AddPart(std::string& payload, std::string_view part) {
  const auto length = static_cast<std::uint32_t>(part.size());
  for (int shift = 24; shift >= 0; shift -= 8) {
    payload += static_cast<char>((length >> shift) & 0xffU);
  }
  payload += part;
}

std::string_view TakePart(std::string_view& payload) {
  std::uint32_t length = 0;
  for (std::size_t i = 0; i < 4 && i < payload.size(); ++i) {
    length = (length << 8U) | static_cast<unsigned char>(payload[i]);
  }
  if (payload.size() < 4 || length > payload.size() - 4) {
    throw std::runtime_error(
        Tr("Your always-on device sent something that cannot be read"));
  }
  const auto part = payload.substr(4, length);
  payload.remove_prefix(4 + part.size());
  return part;
}

// When a file was last changed, in milliseconds; empty if nobody knows.
using Date = std::optional<std::int64_t>;

// A version of a file as it travels: format, deletion flag, path, changes that
// it includes, date, and bytes.
std::string Pack(std::string_view path, const Content& content,
                 const Versions& versions, const Date& date) {
  std::string payload{'\3', content ? '\0' : '\1'};
  AddPart(payload, path);
  AddPart(payload, versions.Text());
  AddPart(payload, date ? std::to_string(*date) : std::string());
  if (content) payload += *content;
  return payload;
}

struct Version {
  std::string path;
  Content content;
  Versions versions;
  Date date;
};

// A date that makes no sense is no reason to go without the file.
Date ReadDate(std::string_view text) {
  std::int64_t date = 0;
  const auto* end = text.data() + text.size();
  const auto read = std::from_chars(text.data(), end, date);
  if (read.ec != std::errc() || read.ptr != end || date <= 0) return {};
  return date;
}

Version Unpack(std::string_view payload) {
  // The first format did not say which changes a version includes, and the
  // second one had no date.
  if (payload.size() < 2 || payload[0] < '\1' || payload[0] > '\3') {
    throw LeftAlone(Tr("Content needs a newer version of Mandu'a"));
  }
  const bool counted = payload[0] != '\1';
  const bool dated = payload[0] == '\3';
  const bool deleted = payload[1] != '\0';
  payload.remove_prefix(2);
  Version version;
  version.path = TakePart(payload);
  if (counted) version.versions = Versions::Read(TakePart(payload));
  if (dated) version.date = ReadDate(TakePart(payload));
  if (!deleted) version.content = std::string(payload);
  if (!counted) {
    version.versions = Versions::Uncounted(
        version.content ? Hash(*version.content, {}) : std::string());
  }
  return version;
}

// Holds an exclusive SQLite lock, which the system releases even after a crash.
sql::Database Lock(const fs::path& root) {
  auto database = sql::Open(root / ".mandua" / "sync.lock");
  if (sqlite3_exec(database.get(), "BEGIN EXCLUSIVE", nullptr, nullptr,
                   nullptr) != SQLITE_OK) {
    throw Busy(Tr("Another synchronization is running"));
  }
  return database;
}

// Waits for what is synchronizing to end, within reason.
sql::Database LockSoon(const fs::path& root) {
  const auto until =
      std::chrono::steady_clock::now() + std::chrono::seconds(30);
  while (true) {
    try {
      return Lock(root);
    } catch (const Busy&) {
      if (std::chrono::steady_clock::now() > until) throw;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
  }
}

class Run {
 public:
  // The final one has nobody to try again after it.
  Run(const fs::path& root, Remote& remote, const VaultKey& key,
      const ProgressListener& progress, bool final)
      : final_(final),
        root_(root),
        remote_(remote),
        key_(key),
        progress_(progress),
        state_(root) {
    const auto self = FindSelf(state_, key.vault_id);
    // Without an identity to keep, one for this time cannot be mistaken for
    // that of another device.
    writer_ = self ? self->id : Hex(RandomBytes(16));
  }

  Report Execute() {
    const auto vault = remote_.Vault();
    if (!vault || vault->id != key_.vault_id) {
      throw std::runtime_error(
          Tr("Your always-on device has other notes now. Connect again"));
    }
    RefuseEmptied();
    if (!IsGone(root_)) GuardFolder(root_);
    left_out_ = state_.AllLeftOut();
    for (const auto& object : remote_.List()) {
      listed_.emplace(object.id, object.revision);
      report_.cursor = std::max(report_.cursor, object.revision);
    }
    ReceiveChanges();
    SendChanges();
    state_.Set(kDated, "1");
    TellRemovals();
    for (auto* paths :
         {&report_.uploaded, &report_.downloaded, &report_.trashed,
          &report_.merged, &report_.conflicts}) {
      std::sort(paths->begin(), paths->end());
    }
    std::sort(report_.pending.begin(), report_.pending.end());
    return std::move(report_);
  }

 private:
  // A file that was removed, by an identifier, and the hash of its content.
  struct Gone {
    Removal removal;
    std::string hash;
  };

  // One whose content came under another name was renamed.
  void TellRemovals() {
    if (removals_.empty()) return;
    std::set<std::string> came;
    for (const auto& path : report_.downloaded) {
      if (const auto entry = state_.Find(path)) came.insert(entry->hash);
    }
    std::map<std::string, std::string> names;
    try {
      const auto devices = ListDevices(root_, remote_, key_);
      for (const auto& device : devices.value_or(std::vector<Device>())) {
        names[device.id] = device.name;
      }
    } catch (const std::exception&) {
      // Who did it is the least of it.
    }
    for (auto& gone : removals_) {
      if (came.contains(gone.hash)) continue;
      const auto name = names.find(gone.removal.by);
      gone.removal.by = name == names.end() ? std::string() : name->second;
      report_.removals.push_back(std::move(gone.removal));
    }
  }

  void Tell(const Progress& progress) const {
    if (progress_) progress_(progress);
  }

  [[noreturn]] static void TellEmptied() {
    throw std::runtime_error(
        Tr("None of your notes are in this folder, so nothing was synchronized "
           "or deleted. Is it the right one?"));
  }

  // A disk that is not connected deleted nothing.
  void RefuseGone() const {
    if (IsGone(root_)) TellEmptied();
  }

  void RefuseEmptied() const {
    int synchronized = 0;
    for (const auto& path : state_.Paths()) {
      if (state_.Find(path)->deleted) continue;
      if (Inspect(root_, path) != Kind::kMissing) return;
      ++synchronized;
    }
    if (synchronized > 1) TellEmptied();
    if (synchronized > 0) RefuseGone();
  }

  // Handles the objects that moved on since the last run.
  void ReceiveChanges() {
    std::map<std::string, std::string> known;
    for (const auto& path : state_.Paths()) {
      known.emplace(ObjectId(key_, path), path);
    }
    // Versions sent before they had a date get it once.
    const bool dated = state_.Setting(kDated).has_value();
    std::vector<std::string> changed;
    for (const auto& [id, revision] : listed_) {
      if (const auto at = known.find(id); at != known.end()) {
        const auto entry = state_.Find(at->second);
        if (revision == entry->revision &&
            (dated || entry->deleted || !at->second.ends_with(".md"))) {
          continue;
        }
      }
      if (const auto left = left_out_.find(id);
          left != left_out_.end() && left->second.revision == revision &&
          left->second.with == Decided()) {
        // The path, which only this device knows, is before the reason.
        const auto& told = left->second.reason;
        const auto line = told.find('\n');
        Leave(told.substr(0, line), told.substr(line + 1));
        continue;
      }
      changed.push_back(id);
    }
    std::size_t done = 0;
    for (const auto& id : changed) {
      Tell({false, done++, changed.size()});
      const auto at = known.find(id);
      Receive(id, at == known.end() ? std::string() : at->second);
    }
  }

  // Combines an object with what is here. One that is damaged or cannot be here
  // is left out and told, so that it does not stop the others. The path is
  // empty if this device has not seen it.
  void Receive(const std::string& id, const std::string& path) {
    const auto blob = remote_.Get(id);
    if (!blob) return;
    if (!path.empty()) handled_.insert(path);
    std::string name = path;
    try {
      const auto version = Open(id, blob->data);
      name = version.path;
      handled_.insert(name);
      Reconcile(blob->revision, version);
      if (left_out_.contains(id)) state_.TakeIn(id);
    } catch (const LeftAlone& error) {
      if (name.empty()) name = error.Path();
      LeaveOut(id, {blob->revision, {}, {}, error.what()}, name);
    } catch (const fs::filesystem_error& error) {
      if (error.code() == std::errc::filename_too_long) {
        LeaveOut(id, {blob->revision, {}, {}, TellLong()}, name);
      } else {
        Leave(name, error.code().message());
      }
    } catch (const Unusable& error) {
      Leave(name, error.what());
    } catch (const Damaged& error) {
      if (path.empty()) {
        AskAgain(id, *blob, error.what());
      } else {
        // Whoever has a later version sees that this one is not, and sends it.
        Resend(path, blob->revision);
      }
    }
  }

  // Those that have an object look at it only when its revision changes, so
  // they do not see that it was damaged later. Each device asks once for the
  // same bytes, as it may be that nobody has them.
  void AskAgain(const std::string& id, const Blob& blob,
                const std::string& reason) {
    const auto damaged = Hash(blob.data, {});
    const auto before = left_out_.find(id);
    auto revision = blob.revision;
    if (before == left_out_.end() || before->second.damaged != damaged) {
      const auto shown = remote_.ShowAgain(id, revision);
      if (!shown) {
        Leave({}, reason);
        return;
      }
      revision = *shown;
      if (revision == report_.cursor + 1) report_.cursor = revision;
    }
    LeaveOut(id, {revision, {}, damaged, reason}, {});
  }

  // Tells that a file stays as it is, once.
  void Leave(const std::string& path, std::string reason,
             bool passing = false) {
    if (!path.empty() && !left_.insert(path).second) return;
    report_.pending.push_back({path, std::move(reason), passing});
  }

  void LeaveOut(const std::string& id, LeftOut left, const std::string& path) {
    left.with = Decided();
    Leave(path, left.reason);
    left.reason = path + '\n' + left.reason;
    state_.LeaveOut(id, left);
  }

  // With another key, an object may be readable.
  std::string Decided() const {
    const auto known = std::count_if(key_.later.begin(), key_.later.end(),
                                     [](const auto& each) {
                                       return !each.empty();
                                     });
    // Where the folder is decides which names are too long on Windows.
    return std::string(kLeavesOut) + ' ' + std::to_string(known) + ' ' +
           std::to_string(root_.native().size());
  }

  static std::string TellLong() {
    return Tr("Its name is too long for this device.");
  }

  // Whether a byte goes on with a character of UTF-8.
  static bool IsInside(char byte) {
    return (static_cast<unsigned char>(byte) & 0xc0U) == 0x80;
  }

  // Sends what is here in place of something that nobody can read.
  void Resend(const std::string& path, std::int64_t revision) {
    if (Inspect(root_, path) == Kind::kSkipped) return;
    const Content local = ReadFile(root_, path);
    const auto entry = state_.Find(path);
    auto versions = entry ? entry->versions : Versions();
    if (Changed(local, entry)) versions = versions.Changed(writer_);
    Upload(path, local, revision, versions);
  }

  // The version in an object.
  Version Open(const std::string& id, std::string_view data) const {
    Version version;
    try {
      version = Unpack(Unseal(key_, id, data));
    } catch (const KeysChanged&) {
      // With all the changes, it says a number that no key has.
      if (!final_) throw;
      throw Damaged(TellDamaged());
    } catch (const LeftAlone&) {
      throw;
    } catch (const std::exception&) {
      throw Damaged(TellDamaged());
    }
    if (ObjectId(key_, version.path) != id) {
      throw Damaged(Tr("Your always-on device sent an unsafe file name"));
    }
    if (!IsSafeRelativePath(version.path)) {
      if (AllowedOnWindows(version.path)) {
        throw LeftAlone(Tr("Your always-on device sent an unsafe file name"));
      }
      throw LeftAlone(Tr("Windows does not allow this name."), version.path);
    }
    return version;
  }

  // Sends what changed here while the server's copy stayed put.
  void SendChanges() {
    std::set<std::string> paths;
    const auto too_large = [this](const std::string& path) {
      Leave(path, Tr("It is larger than {0} MB, so it stays only on this "
                     "device.",
                     kMaxFileBytes >> 20U));
    };
    for (auto& path : LocalFiles(root_, std::numeric_limits<std::size_t>::max(),
                                 too_large)) {
      paths.insert(std::move(path));
    }
    for (auto& path : state_.Paths()) paths.insert(std::move(path));
    for (const auto& path : handled_) paths.erase(path);
    const auto marks = state_.Marks();
    std::size_t done = 0;
    for (const auto& path : paths) {
      Tell({true, done++, paths.size()});
      try {
        Send(path, marks);
      } catch (const fs::filesystem_error& error) {
        Leave(path, error.code().message());
      } catch (const Unusable& error) {
        Leave(path, error.what());
      }
    }
  }

  void Send(const std::string& path, const std::map<std::string, Mark>& marks) {
    const Kind kind = Inspect(root_, path);
    if (kind == Kind::kSkipped) return;
    const auto at = listed_.find(ObjectId(key_, path));
    const std::int64_t revision = at == listed_.end() ? 0 : at->second;
    // Taken before reading, so that a later change is never missed.
    const std::string stamp = Stamp(root_ / PathFromUtf8(path));
    const auto mark = marks.find(path);
    if (mark != marks.end() && !stamp.empty() && mark->second.stamp == stamp &&
        mark->second.revision == revision) {
      return;
    }
    const Content local = ReadFile(root_, path);
    const auto entry = state_.Find(path);
    if (entry && revision == entry->revision && !Changed(local, entry)) {
      if (local && !stamp.empty()) state_.SetStamp(path, stamp);
      return;
    }
    if (!entry && !local) return;
    if (revision != 0) {
      // What it replaces is looked at first: a server that went back gives
      // the same revisions again to something else.
      Receive(ObjectId(key_, path), path);
      return;
    }
    auto versions = entry ? entry->versions : Versions();
    if (Changed(local, entry)) versions = versions.Changed(writer_);
    Upload(path, local, 0, versions);
  }

  static bool Changed(const Content& local, const std::optional<Entry>& base) {
    if (!base || base->deleted) return local.has_value();
    return !local || Hash(*local, {}) != base->hash;
  }

  // Tells why nothing can be written where a file goes.
  void LeaveInPlace(const std::string& path) {
    std::error_code error;
    const auto at = root_ / PathFromUtf8(path);
    if (fs::is_directory(fs::symlink_status(at, error))) {
      return Leave(path, Tr("A folder here has the same name. Rename the "
                            "folder, and this will arrive."));
    }
    // One that is too large is told when it is not sent.
    if (fs::is_regular_file(fs::symlink_status(at, error))) return;
    Leave(path, Tr("Something else here has the same name. Rename it, and this "
                   "will arrive."));
  }

  void Reconcile(std::int64_t revision, const Version& remote) {
    const auto& path = remote.path;
    if (!Fits(root_ / PathFromUtf8(path))) throw LeftAlone(TellLong());
    if (Inspect(root_, path) == Kind::kSkipped) {
      LeaveInPlace(path);
      return;
    }
    if (remote.content && IsTaken(root_, path)) {
      Leave(path, Tr("Another one here has the same name with other capitals. "
                     "Rename that one, and this will arrive."));
      return;
    }
    const Content local = ReadFile(root_, path);
    const auto base = state_.Find(path);
    const auto mine = base ? base->versions : Versions();
    const auto both = mine.With(remote.versions);
    const bool changed = Changed(local, base);
    // The same changes with another content: one of the two lost its count.
    const bool twisted =
        base && mine == remote.versions && Changed(remote.content, base);
    if (local == remote.content) {
      const auto versions =
          changed && both == mine ? both.Changed(writer_) : both;
      const bool dated = !local || KeepEarliest(path, *local, remote.date);
      if (versions == remote.versions && dated) {
        state_.Record(path, revision, local, versions);
      } else {
        Upload(path, local, revision, versions);
      }
    } else if (mine.Include(remote.versions) && base && !twisted) {
      // An old version came back, or only this device changed it.
      Upload(path, local, revision, changed ? mine.Changed(writer_) : mine);
    } else if (remote.versions.Include(mine) && !twisted) {
      Advance(path, revision, local, remote, base);
    } else if (!remote.content) {
      Upload(path, local, revision, both.Changed(writer_));
    } else if (!local) {
      if (!Replace(path, local, remote.content, remote.date)) return;
      report_.downloaded.push_back(path);
      Upload(path, remote.content, revision, both.Changed(writer_));
    } else {
      // Nobody has what both came from, so they cannot be merged.
      Diverge(revision, *local, remote, both.Changed(writer_));
    }
  }

  // The same content was written on the first of two dates; on the other one
  // it only arrived. Returns whether the server has the right one, or it is not
  // worth sending the file again.
  bool KeepEarliest(const std::string& path, const std::string& content,
                    const Date& theirs) const {
    const auto file = root_ / PathFromUtf8(path);
    const auto ours = ChangedAt(file);
    if (!ours) return true;
    if (!theirs || *ours < *theirs - kSameDate) return !path.ends_with(".md");
    if (*ours > *theirs + kSameDate) {
      const std::lock_guard lock(FilesMutex());
      if (ReadFile(root_, path) == content) SetChangedAt(file, *theirs);
    }
    return true;
  }

  // Takes a version that was made from the last one that this device had.
  void Advance(const std::string& path, std::int64_t revision,
               const Content& local, const Version& remote,
               const std::optional<Entry>& base) {
    if (!Changed(local, base) || !local) {
      // Either only the server changed, or a change beats our deletion.
      if (!Replace(path, local, remote.content, remote.date)) return;
      if (local && !remote.content) {
        removals_.push_back(
            {{path, std::exchange(deletion_, {}),
              base ? remote.versions.Since(base->versions) : std::string()},
             Hash(*local, {})});
      }
      state_.Record(path, revision, remote.content, remote.versions);
      (remote.content ? report_.downloaded : report_.trashed).push_back(path);
    } else if (!remote.content) {
      state_.Record(path, revision, remote.content, remote.versions);
      Upload(path, local, revision, remote.versions.Changed(writer_));
    } else if (const auto merged = Merge(path, base, *local, *remote.content)) {
      if (!Replace(path, local, *merged)) return;
      // The server's version is now the base: an interrupted upload resumes.
      state_.Record(path, revision, remote.content, remote.versions);
      report_.merged.push_back(path);
      if (*merged != *remote.content) {
        Upload(path, *merged, revision, remote.versions.Changed(writer_));
      }
    } else {
      Diverge(revision, *local, remote, remote.versions);
    }
  }

  static Content Merge(const std::string& path,
                       const std::optional<Entry>& base,
                       const std::string& local, const std::string& remote) {
    if (!path.ends_with(".md") || !base || base->deleted) return std::nullopt;
    return MergeLines(base->content, local, remote);
  }

  // Keeps both versions: the server's under the name, ours beside it. The
  // given changes are those that the name includes from then on.
  void Diverge(std::int64_t revision, const std::string& local,
               const Version& remote, const Versions& versions) {
    const auto& path = remote.path;
    const std::string copy = FreeName(path);
    if (!Replace(copy, std::nullopt, local,
                 ChangedAt(root_ / PathFromUtf8(path))) ||
        !Replace(path, local, remote.content, remote.date)) {
      return;
    }
    const bool sent = versions == remote.versions;
    // Without a revision it is looked at again if sending is interrupted.
    state_.Record(path, sent ? revision : 0, remote.content, versions);
    handled_.insert(copy);
    report_.conflicts.push_back(copy);
    Upload(copy, local, 0, Versions().Changed(writer_));
    if (!sent) Upload(path, remote.content, revision, versions);
  }

  std::string FreeName(const std::string& path) const {
    const auto slash = path.find_last_of('/');
    auto dot = path.find_last_of('.');
    if (dot == std::string::npos ||
        (slash != std::string::npos && dot < slash)) {
      dot = path.size();
    }
    const auto start = slash == std::string::npos ? 0 : slash + 1;
    for (int number = 1;; ++number) {
      const auto end =
          "-conflict" + (number == 1 ? "" : "-" + std::to_string(number)) +
          (path.size() - dot < kLongestName / 2 ? path.substr(dot) : "");
      auto kept = std::min(dot, start + kLongestName - end.size());
      while (kept > start && IsInside(path[kept])) --kept;
      const auto name = path.substr(0, kept) + end;
      if (Inspect(root_, name) == Kind::kMissing && !state_.Find(name) &&
          !listed_.count(ObjectId(key_, name))) {
        return name;
      }
    }
  }

  // Writes or trashes a file, unless it changed since it was read.
  bool Replace(const std::string& path, const Content& expected,
               const Content& content, const Date& date = std::nullopt) {
    try {
      const std::lock_guard lock(FilesMutex());
      if (ReadFile(root_, path) != expected) {
        Leave(path, Tr("It changed meanwhile, and goes next time."), true);
        return false;
      }
      const auto file = root_ / PathFromUtf8(path);
      if (content) {
        WriteFileAtomically(file, *content, date);
      } else if (expected) {
        deletion_ = MoveToTrash(root_, path, true);
      }
      return true;
    } catch (const std::runtime_error& error) {
      Leave(path, error.what());
      return false;
    }
  }

  void Upload(const std::string& path, const Content& content,
              std::int64_t base, const Versions& versions) {
    // It may have gone since the beginning.
    if (!content) RefuseGone();
    const std::string id = ObjectId(key_, path);
    const auto date =
        content ? ChangedAt(root_ / PathFromUtf8(path)) : std::nullopt;
    const auto revision = remote_.Put(
        id, base, Seal(key_, id, Pack(path, content, versions, date)));
    if (!revision) {
      Leave(path,
            Tr("It changed on another device meanwhile, and goes next "
               "time."),
            true);
      return;
    }
    // Otherwise somebody else sent something in between.
    if (*revision == report_.cursor + 1) report_.cursor = *revision;
    state_.Record(path, *revision, content, versions);
    report_.uploaded.push_back(path);
  }

  const bool final_;
  const fs::path root_;
  Remote& remote_;
  const VaultKey& key_;
  const ProgressListener& progress_;
  State state_;
  std::string writer_;
  std::map<std::string, std::int64_t> listed_;
  std::set<std::string> handled_;
  std::map<std::string, LeftOut> left_out_;
  Report report_;
  std::vector<Gone> removals_;
  // Of the last file that went to the trash.
  std::string deletion_;
  std::set<std::string> left_;
};

}  // namespace

std::string InALine(const LeftFile& file) {
  return file.path.empty() ? file.reason : file.path + ": " + file.reason;
}

std::size_t CountUnsent(const fs::path& root) {
  const State state(root);
  const auto marks = state.Marks();
  std::size_t count = 0;
  std::set<std::string> here;
  for (auto& path : LocalFiles(root)) {
    const auto stamp = Stamp(root / PathFromUtf8(path));
    const auto mark = marks.find(path);
    if (mark == marks.end() || stamp.empty() || mark->second.stamp != stamp) {
      const auto entry = state.Find(path);
      const auto bytes =
          entry && !entry->deleted ? ReadFile(root, path) : std::nullopt;
      if (!bytes || Hash(*bytes, {}) != entry->hash) ++count;
    }
    here.insert(std::move(path));
  }
  for (const auto& path : state.Paths()) {
    if (here.contains(path) || state.Find(path)->deleted) continue;
    if (Inspect(root, path) == Kind::kMissing) ++count;
  }
  return count;
}

bool HoldsFiles(const fs::path& root) {
  return !LocalFiles(root, 1).empty();
}

void Disconnect(const fs::path& root) {
  const auto lock = LockSoon(root);
  ForgetConnection(root);
}

Report Synchronize(const fs::path& root, Remote& remote, const VaultKey& given,
                   const ProgressListener& progress) {
  const auto lock = Lock(root);
  auto key = given;
  const auto run = [&](bool final) {
    CatchUp(root, remote, key);
    return Run(root, remote, key, progress, final).Execute();
  };
  const auto again = [&] {
    try {
      return run(false);
    } catch (const KeysChanged&) {
      // A device was removed in between. What was done until then stays done.
      return run(true);
    }
  };
  Report report;
  try {
    report = again();
  } catch (const Removed& removed) {
    const auto self = FindSelf(State(root), key.vault_id);
    if (self && TellsRemoval(key, removed.Change(), self->id)) {
      // Connecting it again says so.
      State(root).Set(kRemovedSetting, "1");
      throw;
    }
    throw std::runtime_error(
        Tr("Your always-on device refuses this one, and does not prove that "
           "another of your devices removed it"));
  } catch (const Outdated&) {
    throw;
  } catch (const Refused&) {
    State(root).Set(kForgottenSetting, "1");
    throw;
  } catch (const Stranger&) {
    State(root).Set(kForgottenSetting, "1");
    throw;
  }
  if (State state(root); state.Setting(kForgottenSetting) == "1") {
    state.Set(kForgottenSetting, "");
  }
  const auto now = std::chrono::system_clock::now().time_since_epoch();
  State(root).Set(
      "synced_at",
      std::to_string(
          std::chrono::duration_cast<std::chrono::seconds>(now).count()));
  try {
    CheckIn(root, remote, key);
    LearnTheWay(root, remote);
  } catch (const std::exception&) {
    // The notes are synchronized, which is what matters; told the next time.
  }
  return report;
}

}  // namespace mandua::sync
