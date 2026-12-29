#include "mandua/sync/sync.h"

#ifndef _WIN32
#include <sys/stat.h>
#include <time.h>
#endif

#include <algorithm>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>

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

namespace mandua::sync {
namespace {

namespace fs = std::filesystem;

// Empty means the file does not exist.
using Content = std::optional<std::string>;

enum class Kind { kMissing, kFile, kSkipped };

// Looks at a path without following links, so that something unusual is never
// mistaken for a deletion or written through.
Kind Inspect(const fs::path& root, std::string_view path) {
  const fs::path relative = PathFromUtf8(path);
  fs::path at = root;
  for (const auto& part : relative.parent_path()) {
    at /= part;
    const auto status = fs::symlink_status(at);
    if (fs::is_symlink(status)) return Kind::kSkipped;
    if (!fs::is_directory(status)) return Kind::kMissing;
  }
  const auto status = fs::symlink_status(root / relative);
  if (!fs::exists(status)) return Kind::kMissing;
  if (!fs::is_regular_file(status) ||
      fs::file_size(root / relative) > kMaxFileBytes) {
    return Kind::kSkipped;
  }
  return Kind::kFile;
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
    throw std::runtime_error(Tr("Cannot read {0}", path));
  }
  return bytes;
}

// The first ones, up to a number.
std::vector<std::string> LocalFiles(
    const fs::path& root,
    std::size_t most = std::numeric_limits<std::size_t>::max()) {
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
    if (IsSafeRelativePath(path) && Inspect(root, path) == Kind::kFile) {
      paths.push_back(std::move(path));
      if (paths.size() == most) break;
    }
  }
  return paths;
}

// A version of a file as it travels: format, deletion flag, path and bytes.
std::string Pack(std::string_view path, const Content& content) {
  std::string payload{'\1', content ? '\0' : '\1'};
  const auto length = static_cast<std::uint32_t>(path.size());
  for (int shift = 24; shift >= 0; shift -= 8) {
    payload += static_cast<char>((length >> shift) & 0xffU);
  }
  payload += path;
  if (content) payload += *content;
  return payload;
}

struct Version {
  std::string path;
  Content content;
};

Version Unpack(std::string_view payload) {
  if (payload.size() < 6 || payload[0] != '\1') {
    throw std::runtime_error(Tr("Content needs a newer version of Mandu'a"));
  }
  std::uint32_t length = 0;
  for (std::size_t i = 2; i < 6; ++i) {
    length = (length << 8U) | static_cast<unsigned char>(payload[i]);
  }
  if (length > payload.size() - 6) {
    throw std::runtime_error(Tr("The server returned malformed content"));
  }
  Version version{std::string(payload.substr(6, length)), std::nullopt};
  if (payload[1] == '\0') version.content = payload.substr(6 + length);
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

class Run {
 public:
  Run(const fs::path& root, Remote& remote, const VaultKey& key,
      const ProgressListener& progress)
      : root_(root),
        remote_(remote),
        key_(key),
        progress_(progress),
        state_(root) {}

  Report Execute() {
    const auto vault = remote_.Vault();
    if (!vault || vault->id != key_.vault_id) {
      throw std::runtime_error(
          Tr("The server holds another vault; run sync setup again"));
    }
    RefuseEmptied();
    for (const auto& object : remote_.List()) {
      listed_.emplace(object.id, object.revision);
      report_.cursor = std::max(report_.cursor, object.revision);
    }
    ReceiveChanges();
    SendChanges();
    for (auto* paths :
         {&report_.uploaded, &report_.downloaded, &report_.trashed,
          &report_.merged, &report_.conflicts, &report_.pending}) {
      std::sort(paths->begin(), paths->end());
    }
    return std::move(report_);
  }

 private:
  void Tell(const Progress& progress) const {
    if (progress_) progress_(progress);
  }

  void RefuseEmptied() const {
    int synchronized = 0;
    for (const auto& path : state_.Paths()) {
      if (state_.Find(path)->deleted) continue;
      if (Inspect(root_, path) != Kind::kMissing) return;
      ++synchronized;
    }
    if (synchronized > 1) {
      throw std::runtime_error(
          Tr("Every synchronized file is gone; is this the right directory?"));
    }
  }

  // Handles the objects that moved on since the last run.
  void ReceiveChanges() {
    std::map<std::string, std::string> known;
    for (const auto& path : state_.Paths()) {
      known.emplace(ObjectId(key_, path), path);
    }
    std::vector<std::string> changed;
    for (const auto& [id, revision] : listed_) {
      if (const auto at = known.find(id); at != known.end()) {
        const auto entry = state_.Find(at->second);
        // An older revision is a server restored from a backup: keep ours.
        if (revision <= entry->revision) continue;
      }
      changed.push_back(id);
    }
    std::size_t done = 0;
    for (const auto& id : changed) {
      Tell({false, done++, changed.size()});
      const auto blob = remote_.Get(id);
      if (!blob) continue;
      const Version version = Unpack(Unseal(key_, id, blob->data));
      if (!IsSafeRelativePath(version.path) ||
          ObjectId(key_, version.path) != id) {
        throw std::runtime_error(Tr("The server returned an unsafe file name"));
      }
      handled_.insert(version.path);
      Reconcile(version.path, blob->revision, version.content);
    }
  }

  // Sends what changed here while the server's copy stayed put.
  void SendChanges() {
    std::set<std::string> paths;
    for (auto& path : LocalFiles(root_)) paths.insert(std::move(path));
    for (auto& path : state_.Paths()) paths.insert(std::move(path));
    for (const auto& path : handled_) paths.erase(path);
    const auto marks = state_.Marks();
    std::size_t done = 0;
    for (const auto& path : paths) {
      Tell({true, done++, paths.size()});
      const Kind kind = Inspect(root_, path);
      if (kind == Kind::kSkipped) continue;
      const auto at = listed_.find(ObjectId(key_, path));
      const std::int64_t revision = at == listed_.end() ? 0 : at->second;
      // Taken before reading, so that a later change is never missed.
      const std::string stamp = Stamp(root_ / PathFromUtf8(path));
      const auto mark = marks.find(path);
      if (mark != marks.end() && !stamp.empty() &&
          mark->second.stamp == stamp && mark->second.revision == revision) {
        continue;
      }
      const Content local = ReadFile(root_, path);
      const auto entry = state_.Find(path);
      if (entry && revision == entry->revision && !Changed(local, entry)) {
        if (local && !stamp.empty()) state_.SetStamp(path, stamp);
        continue;
      }
      if (!entry && !local) continue;
      Upload(path, local, revision);
    }
  }

  static bool Changed(const Content& local, const std::optional<Entry>& base) {
    if (!base || base->deleted) return local.has_value();
    return !local || Hash(*local, {}) != base->hash;
  }

  void Reconcile(const std::string& path, std::int64_t revision,
                 const Content& remote) {
    if (Inspect(root_, path) == Kind::kSkipped) {
      report_.pending.push_back(
          Tr("{0}: something else is in its place", path));
      return;
    }
    const Content local = ReadFile(root_, path);
    const auto base = state_.Find(path);
    if (local == remote) {
      state_.Record(path, revision, remote);
    } else if (!Changed(local, base) || !local) {
      // Either only the server changed, or a change beats our deletion.
      if (!Replace(path, local, remote)) return;
      state_.Record(path, revision, remote);
      (remote ? report_.downloaded : report_.trashed).push_back(path);
    } else if (!remote) {
      state_.Record(path, revision, remote);
      Upload(path, local, revision);
    } else if (const auto merged = Merge(path, base, *local, *remote)) {
      if (!Replace(path, local, *merged)) return;
      // The server's version is now the base: an interrupted upload resumes.
      state_.Record(path, revision, remote);
      report_.merged.push_back(path);
      if (*merged != *remote) Upload(path, *merged, revision);
    } else {
      Diverge(path, revision, *local, *remote);
    }
  }

  static Content Merge(const std::string& path,
                       const std::optional<Entry>& base,
                       const std::string& local, const std::string& remote) {
    if (!path.ends_with(".md") || !base || base->deleted) return std::nullopt;
    return MergeLines(base->content, local, remote);
  }

  // Keeps both versions: the server's under the name, ours beside it.
  void Diverge(const std::string& path, std::int64_t revision,
               const std::string& local, const std::string& remote) {
    const std::string copy = FreeName(path);
    if (!Replace(copy, std::nullopt, local) || !Replace(path, local, remote)) {
      return;
    }
    state_.Record(path, revision, remote);
    handled_.insert(copy);
    report_.conflicts.push_back(copy);
    Upload(copy, local, 0);
  }

  std::string FreeName(const std::string& path) const {
    const auto slash = path.find_last_of('/');
    auto dot = path.find_last_of('.');
    if (dot == std::string::npos ||
        (slash != std::string::npos && dot < slash)) {
      dot = path.size();
    }
    for (int number = 1;; ++number) {
      const std::string name =
          path.substr(0, dot) + "-conflict" +
          (number == 1 ? "" : "-" + std::to_string(number)) + path.substr(dot);
      if (Inspect(root_, name) == Kind::kMissing && !state_.Find(name) &&
          !listed_.count(ObjectId(key_, name))) {
        return name;
      }
    }
  }

  // Writes or trashes a file, unless it changed since it was read.
  bool Replace(const std::string& path, const Content& expected,
               const Content& content) {
    try {
      const std::lock_guard lock(FilesMutex());
      if (ReadFile(root_, path) != expected) {
        report_.pending.push_back(Tr("{0}: changed while synchronizing", path));
        return false;
      }
      const auto file = root_ / PathFromUtf8(path);
      if (content) {
        WriteFileAtomically(file, *content);
      } else if (expected) {
        MoveToTrash(root_, path, true);
      }
      return true;
    } catch (const std::runtime_error& error) {
      report_.pending.push_back(path + ": " + error.what());
      return false;
    }
  }

  void Upload(const std::string& path, const Content& content,
              std::int64_t base) {
    const std::string id = ObjectId(key_, path);
    const auto revision =
        remote_.Put(id, base, Seal(key_, id, Pack(path, content)));
    if (!revision) {
      report_.pending.push_back(
          Tr("{0}: changed on the server meanwhile", path));
      return;
    }
    // Otherwise somebody else sent something in between.
    if (*revision == report_.cursor + 1) report_.cursor = *revision;
    state_.Record(path, *revision, content);
    report_.uploaded.push_back(path);
  }

  const fs::path root_;
  Remote& remote_;
  const VaultKey& key_;
  const ProgressListener& progress_;
  State state_;
  std::map<std::string, std::int64_t> listed_;
  std::set<std::string> handled_;
  Report report_;
};

}  // namespace

bool HoldsFiles(const fs::path& root) {
  return !LocalFiles(root, 1).empty();
}

Report Synchronize(const fs::path& root, Remote& remote, const VaultKey& given,
                   const ProgressListener& progress) {
  const auto lock = Lock(root);
  auto key = given;
  const auto run = [&] {
    CatchUp(root, remote, key);
    return Run(root, remote, key, progress).Execute();
  };
  const auto again = [&] {
    try {
      return run();
    } catch (const KeysChanged&) {
      // A device was removed in between. What was done until then stays done.
      return run();
    }
  };
  Report report;
  try {
    report = again();
  } catch (const Removed& removed) {
    const auto self = FindSelf(State(root), key.vault_id);
    if (self && TellsRemoval(key, removed.Change(), self->id)) throw;
    throw std::runtime_error(
        Tr("Your always-on device refuses this one, and does not prove that "
           "another of your devices removed it"));
  }
  const auto now = std::chrono::system_clock::now().time_since_epoch();
  State(root).Set(
      "synced_at",
      std::to_string(
          std::chrono::duration_cast<std::chrono::seconds>(now).count()));
  try {
    CheckIn(root, remote, key);
  } catch (const std::exception&) {
    // The notes are synchronized, which is what matters; told the next time.
  }
  return report;
}

}  // namespace mandua::sync
