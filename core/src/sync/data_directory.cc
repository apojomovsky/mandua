#include "mandua/sync/data_directory.h"

#include <algorithm>
#include <ctime>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

#include "mandua/files.h"
#include "mandua/sync/server_store.h"
#include "mandua/sync/sync.h"

#include "sqlite.h"

namespace mandua::sync {
namespace {

namespace fs = std::filesystem;

constexpr auto kPrivate = fs::perms::owner_read | fs::perms::owner_write;

// Holds an exclusive SQLite lock, which the system releases even after a crash.
sql::Database Lock(const fs::path& path, const char* busy) {
  auto database = sql::Open(path);
  if (sqlite3_exec(database.get(), "BEGIN EXCLUSIVE", nullptr, nullptr,
                   nullptr) != SQLITE_OK) {
    if (sqlite3_errcode(database.get()) == SQLITE_BUSY) {
      throw Busy(busy);
    }
    sql::Fail(database.get(), "Cannot lock the data directory");
  }
  return database;
}

// A file that disappears unless it is moved to its final name.
class Draft {
 public:
  explicit Draft(fs::path path) : path_(std::move(path)) { Discard(); }
  ~Draft() { Discard(); }
  Draft(const Draft&) = delete;
  Draft& operator=(const Draft&) = delete;

  const fs::path& Path() const { return path_; }

  // The bytes reach the disk before the name does.
  void MoveTo(const fs::path& destination) {
    fs::permissions(path_, kPrivate);
    Flush(path_);
    fs::rename(path_, destination);
    Flush(destination.parent_path());
  }

 private:
  static void Flush([[maybe_unused]] const fs::path& path) {
#ifndef _WIN32
    const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    const bool flushed = file >= 0 && fsync(file) == 0;
    const std::error_code error(errno, std::generic_category());
    if (file >= 0) close(file);
    if (!flushed) throw fs::filesystem_error("Cannot flush", path, error);
#endif
  }

  void Discard() const {
    std::error_code error;
    fs::remove(path_, error);
  }

  fs::path path_;
};

std::int64_t Number(sqlite3* database, const char* query) {
  const auto statement = sql::Prepare(database, query);
  return sql::Step(database, statement.get())
             ? sqlite3_column_int64(statement.get(), 0)
             : 0;
}

// Highest revision a device may have seen from a database.
std::int64_t LastRevision(sqlite3* database) {
  auto last = std::max(Number(database, "SELECT MAX(revision) FROM objects"),
                       Number(database, "PRAGMA user_version"));
  if (Number(database,
             "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND "
             "name = 'restored'") != 0) {
    last = std::max(last, Number(database, "SELECT revision FROM restored"));
  }
  return last;
}

void RequireSound(sqlite3* database) {
  const auto check = sql::Prepare(database, "PRAGMA integrity_check");
  if (!sql::Step(database, check.get()) ||
      sql::Column(check.get(), 0) != "ok") {
    throw std::runtime_error("it is damaged");
  }
  if (Number(database,
             "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND "
             "name IN ('vault', 'objects')") != 2) {
    throw std::runtime_error("it holds no server data");
  }
}

// Takes who may enter from the database that is replaced, as a backup does not
// know who was removed later. Does nothing if it is of other notes, or if the
// backup knows more.
void KeepWhoIsIn(const fs::path& restored, const fs::path& before) {
  // So that both have the same columns.
  static_cast<void>(ServerStore(restored));
  static_cast<void>(ServerStore(before));
  const auto database = sql::Open(restored);
  const auto attach = sql::Prepare(database.get(), "ATTACH ? AS before");
  const auto name = before.u8string();
  sql::Bind(database.get(), attach.get(), 1,
            std::string(name.begin(), name.end()));
  sql::Run(database.get(), attach.get());
  if (Number(database.get(),
             "SELECT EXISTS(SELECT 1 FROM main.vault m JOIN before.vault b "
             "ON m.id = b.id AND m.lock = b.lock) AND NOT EXISTS("
             "SELECT 1 FROM main.changes m LEFT JOIN before.changes b "
             "USING(number) WHERE b.change IS NOT m.change)") == 0) {
    return;
  }
  sql::Execute(database.get(),
               "BEGIN;"
               "INSERT OR REPLACE INTO main.changes "
               "SELECT * FROM before.changes;"
               "DELETE FROM main.devices;"
               "INSERT INTO main.devices SELECT * FROM before.devices;"
               "DELETE FROM main.invitations;"
               "UPDATE main.vault SET joining = "
               "(SELECT joining FROM before.vault);"
               "INSERT OR REPLACE INTO main.relays "
               "SELECT * FROM before.relays;"
               "COMMIT");
}

// A name nothing uses yet, telling when the database was replaced.
fs::path Aside(const fs::path& directory) {
  const std::time_t now = std::time(nullptr);
  std::string stamp(32, '\0');
  stamp.resize(std::strftime(stamp.data(), stamp.size(), "%Y%m%d-%H%M%S",
                             std::gmtime(&now)));
  for (int i = 1;; ++i) {
    auto path =
        directory / ("replaced-" + stamp +
                     (i > 1 ? "-" + std::to_string(i) : "") + ".sqlite");
    if (!fs::exists(path)) return path;
  }
}

fs::path WithSuffix(fs::path path, const char* suffix) {
  path += suffix;
  return path;
}

}  // namespace

fs::path ServerDatabase(const fs::path& directory) {
  return directory / "server.sqlite";
}

fs::path WaitingFile(const fs::path& directory) {
  return directory / "waiting";
}

struct DataLock::Impl {
  sql::Database database;
};

DataLock::DataLock(const fs::path& directory) {
  fs::create_directories(directory);
#ifndef _WIN32
  if (access(directory.c_str(), W_OK) != 0) {
    throw std::runtime_error("Cannot write to " + directory.string() +
                             ": run the server as the owner of that directory");
  }
#endif
  impl_.reset(new Impl{Lock(directory / ".server.lock",
                            "A server is already using this directory")});
}

DataLock::~DataLock() = default;

std::string MountProblem(std::string_view mountinfo,
                         std::string_view directory) {
  constexpr const char* how =
      ". Mount a directory of this computer there, for example with "
      "-v /srv/mandua:";
  std::string problem =
      "nothing is mounted on it, so the data would be lost "
      "with the container";
  std::istringstream lines{std::string(mountinfo)};
  for (std::string line; std::getline(lines, line);) {
    // Fields: id, parent, device, root, mount point, options, any number of
    // tags, a dash, type.
    std::istringstream text(line);
    std::vector<std::string> fields;
    for (std::string field; text >> field;) fields.push_back(field);
    if (fields.size() < 6 || fields[4] != directory) continue;
    const auto dash = std::find(fields.begin() + 6, fields.end(), "-");
    const bool memory = dash != fields.end() && dash + 1 != fields.end() &&
                        *(dash + 1) == "tmpfs";
    const fs::path root(fields[3]);
    const bool volume =
        root.filename() == "_data" &&
        root.parent_path().parent_path().filename() == "volumes";
    problem = memory   ? "it is kept in memory only"
              : volume ? "it is a Docker volume, which is easy to miss in "
                         "backups and to erase in a clean-up"
                       : "";
  }
  if (problem.empty()) return problem;
  return "Refusing to keep data in " + std::string(directory) + ": " + problem +
         how + std::string(directory);
}

fs::path BackUp(const fs::path& directory) {
  const auto source = ServerDatabase(directory);
  if (!fs::exists(source)) {
    throw std::runtime_error("There is no server data in " +
                             directory.string());
  }
  const auto lock =
      Lock(directory / ".backup.lock", "Another backup is running");
  Draft draft(directory / ".backup.partial");
  {
    const auto database = sql::Open(source);
    sqlite3_busy_timeout(database.get(), 5000);
    const auto copy = sql::Prepare(database.get(), "VACUUM INTO ?");
    const auto name = draft.Path().u8string();
    sql::Bind(database.get(), copy.get(), 1,
              std::string(name.begin(), name.end()));
    sql::Run(database.get(), copy.get());
  }
  auto destination = directory / "backup.sqlite";
  draft.MoveTo(destination);
  return destination;
}

fs::path Restore(const fs::path& directory, const fs::path& backup,
                 bool* forgets) {
  if (forgets != nullptr) *forgets = false;
  if (!fs::is_regular_file(backup)) {
    throw std::runtime_error("There is no file " + backup.string());
  }
  const DataLock lock(directory);
  const auto database = ServerDatabase(directory);
  Draft draft(directory / ".restore.partial");
  fs::copy_file(backup, draft.Path());
  fs::permissions(draft.Path(), kPrivate);
  std::int64_t last = 0;
  try {
    RequireSound(sql::Open(draft.Path()).get());
  } catch (const std::exception& error) {
    throw std::runtime_error("Cannot restore " + backup.string() + ": " +
                             error.what());
  }
  if (fs::exists(database)) {
    try {
      last = LastRevision(sql::Open(database).get());
      KeepWhoIsIn(draft.Path(), database);
    } catch (const std::exception&) {
      // A damaged database is a good reason to restore.
      if (forgets != nullptr) *forgets = true;
    }
  }
  try {
    const auto copy = sql::Open(draft.Path());
    sql::Execute(copy.get(), "PRAGMA journal_mode=DELETE");
    // Far from any revision given since the backup, which a device would
    // otherwise take for the one it knows.
    last = std::max(last, LastRevision(copy.get())) + 1000000;
    sql::Execute(copy.get(), ("CREATE TABLE IF NOT EXISTS restored("
                              "one INTEGER PRIMARY KEY CHECK (one = 1), "
                              "revision INTEGER NOT NULL);"
                              "INSERT OR REPLACE INTO restored VALUES(1, " +
                              std::to_string(last) + ")")
                                 .c_str());
  } catch (const std::exception& error) {
    throw std::runtime_error("Cannot restore " + backup.string() + ": " +
                             error.what());
  }
  fs::path aside;
  if (fs::exists(database)) {
    aside = Aside(directory);
    // The other two hold its latest changes after a crash.
    for (const char* suffix : {"", "-wal", "-shm"}) {
      const auto file = WithSuffix(database, suffix);
      if (fs::exists(file)) fs::rename(file, WithSuffix(aside, suffix));
    }
  }
  draft.MoveTo(database);
  return aside;
}

}  // namespace mandua::sync
