#include "sync/state.h"

#include <charconv>
#include <chrono>

#include "mandua/sync/sync.h"

#include "sync/crypto.h"

namespace mandua::sync {
namespace {

namespace fs = std::filesystem;

// The database holds the vault key, so it is private before anything is in it.
sql::Database OpenPrivately(const fs::path& root) {
  const auto path = root / ".mandua" / "sync.sqlite";
  auto database = sql::Open(path);
  fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write);
  // Another interface may be writing to it.
  sqlite3_busy_timeout(database.get(), 5000);
  return database;
}

bool IsMarkdown(std::string_view path) {
  return path.ends_with(".md");
}

}  // namespace

State::State(const fs::path& root) : database_(OpenPrivately(root)) {
  // A record lost to a power cut is only reconciled again on the next run.
  sql::Execute(database_.get(),
               "PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL;"
               "CREATE TABLE IF NOT EXISTS config("
               "name TEXT PRIMARY KEY, value BLOB NOT NULL);"
               "CREATE TABLE IF NOT EXISTS files("
               "path TEXT PRIMARY KEY, revision INTEGER NOT NULL, "
               "deleted INTEGER NOT NULL, hash BLOB NOT NULL, "
               "content BLOB NOT NULL)");
  const auto column = sql::Prepare(
      database_.get(),
      "SELECT 1 FROM pragma_table_info('files') WHERE name = 'stamp'");
  if (!sql::Step(database_.get(), column.get())) {
    sql::Execute(database_.get(),
                 "ALTER TABLE files ADD COLUMN stamp TEXT NOT NULL DEFAULT ''");
  }
}

std::vector<std::string> State::Paths() const {
  auto* database = database_.get();
  const auto query = sql::Prepare(database, "SELECT path FROM files");
  std::vector<std::string> paths;
  while (sql::Step(database, query.get())) {
    paths.push_back(sql::Column(query.get(), 0));
  }
  return paths;
}

std::map<std::string, Mark> State::Marks() const {
  auto* database = database_.get();
  const auto query =
      sql::Prepare(database, "SELECT path, revision, stamp FROM files");
  std::map<std::string, Mark> marks;
  while (sql::Step(database, query.get())) {
    marks.emplace(sql::Column(query.get(), 0),
                  Mark{sqlite3_column_int64(query.get(), 1),
                       sql::Column(query.get(), 2)});
  }
  return marks;
}

void State::SetStamp(std::string_view path, std::string_view stamp) {
  auto* database = database_.get();
  const auto write =
      sql::Prepare(database, "UPDATE files SET stamp = ? WHERE path = ?");
  sql::Bind(database, write.get(), 1, stamp);
  sql::Bind(database, write.get(), 2, path);
  sql::Run(database, write.get());
}

std::optional<Entry> State::Find(std::string_view path) const {
  auto* database = database_.get();
  const auto query = sql::Prepare(database,
                                  "SELECT revision, deleted, hash, content "
                                  "FROM files WHERE path = ?");
  sql::Bind(database, query.get(), 1, path);
  if (!sql::Step(database, query.get())) return std::nullopt;
  return Entry{sqlite3_column_int64(query.get(), 0),
               sqlite3_column_int(query.get(), 1) != 0,
               sql::Column(query.get(), 2), sql::Column(query.get(), 3)};
}

void State::Record(std::string_view path, std::int64_t revision,
                   const std::optional<std::string>& content) {
  auto* database = database_.get();
  const auto write = sql::Prepare(
      database,
      "INSERT OR REPLACE INTO files(path, revision, deleted, hash, content) "
      "VALUES(?, ?, ?, ?, ?)");
  sql::Bind(database, write.get(), 1, path);
  sql::Bind(database, write.get(), 2, static_cast<sqlite3_int64>(revision));
  sql::Bind(database, write.get(), 3,
            static_cast<sqlite3_int64>(content ? 0 : 1));
  sql::BindBlob(database, write.get(), 4,
                content ? Hash(*content, {}) : std::string());
  sql::BindBlob(database, write.get(), 5,
                content && IsMarkdown(path) ? std::string_view(*content)
                                            : std::string_view());
  sql::Run(database, write.get());
}

std::optional<std::string> State::Setting(std::string_view name) const {
  auto* database = database_.get();
  const auto query =
      sql::Prepare(database, "SELECT value FROM config WHERE name = ?");
  sql::Bind(database, query.get(), 1, name);
  if (!sql::Step(database, query.get())) return std::nullopt;
  return sql::Column(query.get(), 0);
}

void State::Set(std::string_view name, std::string_view value) {
  auto* database = database_.get();
  const auto write =
      sql::Prepare(database, "INSERT OR REPLACE INTO config VALUES(?, ?)");
  sql::Bind(database, write.get(), 1, name);
  sql::BindBlob(database, write.get(), 2, value);
  sql::Run(database, write.get());
}

void State::ForgetFiles() {
  sql::Execute(database_.get(), "DELETE FROM files");
}

void SaveConfig(const fs::path& root, const DeviceConfig& config) {
  State state(root);
  if (state.Setting("vault_id") != config.key.vault_id) state.ForgetFiles();
  state.Set("url", config.server.url);
  state.Set("token", config.server.token);
  state.Set("allow_http", config.server.allow_http ? "1" : "0");
  state.Set("fingerprint", config.server.fingerprint);
  state.Set("vault_id", config.key.vault_id);
  state.Set("key", config.key.key);
}

std::optional<std::chrono::system_clock::time_point> LastSynchronized(
    const fs::path& root) {
  if (!fs::exists(root / ".mandua" / "sync.sqlite")) return std::nullopt;
  const auto text = State(root).Setting("synced_at");
  std::int64_t seconds = 0;
  if (!text ||
      std::from_chars(text->data(), text->data() + text->size(), seconds).ec !=
          std::errc()) {
    return std::nullopt;
  }
  return std::chrono::system_clock::time_point(std::chrono::seconds(seconds));
}

std::optional<DeviceConfig> LoadConfig(const fs::path& root) {
  if (!fs::exists(root / ".mandua" / "sync.sqlite")) return std::nullopt;
  const State state(root);
  const auto url = state.Setting("url");
  const auto token = state.Setting("token");
  const auto vault = state.Setting("vault_id");
  const auto key = state.Setting("key");
  if (!url || !token || !vault || !key) return std::nullopt;
  return DeviceConfig{{*url, *token, state.Setting("allow_http") == "1",
                       state.Setting("fingerprint").value_or("")},
                      {*vault, *key}};
}

}  // namespace mandua::sync
