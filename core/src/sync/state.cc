#include "sync/state.h"

#include <array>
#include <charconv>
#include <chrono>
#include <stdexcept>

#include "mandua/language.h"
#include "mandua/sync/sync.h"

#include "sync/crypto.h"
#include "sync/secret_files.h"

namespace mandua::sync {
namespace {

namespace fs = std::filesystem;

// Folder of their secrets.
constexpr const char* kConnections = "connections";
// What earlier versions kept in the record.
constexpr std::array kSecrets = {"url", "token", "allow_http", "fingerprint",
                                 "key"};
// Set while the space those had may still hold them.
constexpr const char* kTraces = "traces";

// The database holds the text of notes, so it is private before it has any.
sql::Database OpenPrivately(const fs::path& root) {
  const auto path = root / ".mandua" / "sync.sqlite";
  auto database = sql::Open(path);
  fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write);
  // Another interface may be writing to it.
  sqlite3_busy_timeout(database.get(), 5000);
  return database;
}

void WriteSecrets(const std::string& name, const DeviceConfig& config) {
  std::vector<std::string> later;
  for (const auto& key : config.key.later) later.push_back(Hex(key));
  WriteSecret(kConnections, name,
              {{"url", config.server.url},
               {"token", config.server.token},
               {"allow_http", config.server.allow_http},
               {"fingerprint", Hex(config.server.fingerprint)},
               {"away", config.server.away.id},
               {"relays", config.server.away.relays},
               {"relays_chosen", config.server.away.chosen},
               {"vault_id", Hex(config.key.vault_id)},
               {"key", Hex(config.key.key)},
               {"lock", Hex(config.key.lock)},
               {"later", later},
               {"changes", config.key.changes},
               {"joining", Hex(config.key.joining)},
               {"membership", config.key.membership}});
}

std::optional<DeviceConfig> ReadSecrets(const std::string& name) {
  const auto json = ReadSecret(kConnections, name);
  if (!json) return std::nullopt;
  const auto bytes = [&json](const char* field) {
    return Unhex(json->at(field).get<std::string>());
  };
  try {
    std::vector<std::string> later;
    for (const auto& key : json->value("later", std::vector<std::string>())) {
      later.push_back(Unhex(key));
    }
    return DeviceConfig{
        {json->at("url").get<std::string>(),
         json->at("token").get<std::string>(),
         json->at("allow_http").get<bool>(),
         bytes("fingerprint"),
         {},
         {json->value("away", ""),
          json->value("relays", std::vector<std::string>()),
          json->value("relays_chosen", false)}},
        {bytes("vault_id"), bytes("key"), Unhex(json->value("lock", "")),
         std::move(later), json->value("changes", std::vector<std::string>()),
         Unhex(json->value("joining", "")), json->value("membership", "")}};
  } catch (const std::exception&) {
    return std::nullopt;
  }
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
               "content BLOB NOT NULL);"
               "CREATE TABLE IF NOT EXISTS left_out("
               "id TEXT PRIMARY KEY, revision INTEGER NOT NULL, "
               "decided TEXT NOT NULL, damaged BLOB NOT NULL, "
               "reason TEXT NOT NULL)");
  for (const std::string added : {"stamp", "versions"}) {
    const auto column =
        sql::Prepare(database_.get(),
                     "SELECT 1 FROM pragma_table_info('files') WHERE name = ?");
    sql::Bind(database_.get(), column.get(), 1, added);
    if (!sql::Step(database_.get(), column.get())) {
      sql::Execute(database_.get(), ("ALTER TABLE files ADD COLUMN " + added +
                                     " TEXT NOT NULL DEFAULT ''")
                                        .c_str());
    }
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
  const auto query =
      sql::Prepare(database,
                   "SELECT revision, deleted, hash, content, versions "
                   "FROM files WHERE path = ?");
  sql::Bind(database, query.get(), 1, path);
  if (!sql::Step(database, query.get())) return std::nullopt;
  const auto hash = sql::Column(query.get(), 2);
  const auto versions = sql::Column(query.get(), 4);
  return Entry{
      sqlite3_column_int64(query.get(), 0),
      sqlite3_column_int(query.get(), 1) != 0, hash,
      sql::Column(query.get(), 3),
      versions.empty() ? Versions::Uncounted(hash) : Versions::Read(versions)};
}

void State::Record(std::string_view path, std::int64_t revision,
                   const std::optional<std::string>& content,
                   const Versions& versions) {
  auto* database = database_.get();
  const auto write = sql::Prepare(
      database,
      "INSERT OR REPLACE INTO files(path, revision, deleted, hash, content, "
      "versions) VALUES(?, ?, ?, ?, ?, ?)");
  sql::Bind(database, write.get(), 1, path);
  sql::Bind(database, write.get(), 2, static_cast<sqlite3_int64>(revision));
  sql::Bind(database, write.get(), 3,
            static_cast<sqlite3_int64>(content ? 0 : 1));
  sql::BindBlob(database, write.get(), 4,
                content ? Hash(*content, {}) : std::string());
  sql::BindBlob(database, write.get(), 5,
                content && IsMarkdown(path) ? std::string_view(*content)
                                            : std::string_view());
  sql::Bind(database, write.get(), 6, versions.Text());
  sql::Run(database, write.get());
}

std::map<std::string, LeftOut> State::AllLeftOut() const {
  const auto query = sql::Prepare(
      database_.get(),
      "SELECT id, revision, decided, damaged, reason FROM left_out");
  std::map<std::string, LeftOut> all;
  while (sql::Step(database_.get(), query.get())) {
    all[sql::Column(query.get(), 0)] = {
        sqlite3_column_int64(query.get(), 1), sql::Column(query.get(), 2),
        sql::Column(query.get(), 3), sql::Column(query.get(), 4)};
  }
  return all;
}

void State::LeaveOut(std::string_view id, const LeftOut& left) {
  const auto write = sql::Prepare(
      database_.get(), "INSERT OR REPLACE INTO left_out VALUES(?, ?, ?, ?, ?)");
  sql::Bind(database_.get(), write.get(), 1, id);
  sql::Bind(database_.get(), write.get(), 2,
            static_cast<sqlite3_int64>(left.revision));
  sql::Bind(database_.get(), write.get(), 3, left.with);
  sql::BindBlob(database_.get(), write.get(), 4, left.damaged);
  sql::Bind(database_.get(), write.get(), 5, left.reason);
  sql::Run(database_.get(), write.get());
}

void State::TakeIn(std::string_view id) {
  const auto write =
      sql::Prepare(database_.get(), "DELETE FROM left_out WHERE id = ?");
  sql::Bind(database_.get(), write.get(), 1, id);
  sql::Run(database_.get(), write.get());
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

void State::Drop(std::string_view name) {
  auto* database = database_.get();
  const auto write =
      sql::Prepare(database, "DELETE FROM config WHERE name = ?");
  sql::Bind(database, write.get(), 1, name);
  sql::Run(database, write.get());
}

std::optional<std::string> State::Connect(const DeviceConfig& config,
                                          const std::string& name,
                                          bool moving) {
  std::optional<std::string> unused;
  sql::Transaction(database_.get(), [&] {
    unused = Setting("connection");
    if (moving && unused) {
      // Another program moved it in the meantime.
      unused = name;
      return;
    }
    if (Setting("vault_id") != config.key.vault_id) ForgetFiles();
    Set("vault_id", config.key.vault_id);
    Set("connection", name);
    if (!Setting("key")) return;
    for (const char* secret : kSecrets) Drop(secret);
    Set(kTraces, "1");
  });
  return unused;
}

std::pair<std::string, std::string> State::Disconnect() {
  std::pair<std::string, std::string> unused;
  sql::Transaction(database_.get(), [&] {
    unused = {Setting("connection").value_or(""),
              Setting(kDeviceSetting).value_or("")};
    for (const char* table : {"files", "left_out", "config"}) {
      sql::Execute(database_.get(),
                   (std::string("DELETE FROM ") + table).c_str());
    }
    Set(kTraces, "1");
  });
  return unused;
}

void State::ClearTraces() {
  if (!Setting(kTraces)) return;
  auto* database = database_.get();
  try {
    sql::Execute(database, "VACUUM");
    // Tells whether others were reading, and so whether anything is left.
    const auto checkpoint =
        sql::Prepare(database, "PRAGMA wal_checkpoint(TRUNCATE)");
    if (!sql::Step(database, checkpoint.get()) ||
        sqlite3_column_int(checkpoint.get(), 0) != 0) {
      return;
    }
  } catch (const std::exception&) {
    return;  // In use: tried again the next time.
  }
  Drop(kTraces);
}

namespace {

void Keep(const fs::path& root, const DeviceConfig& config, bool moving) {
  State state(root);
  const auto name = NewSecretName();
  WriteSecrets(name, config);
  const auto unused = state.Connect(config, name, moving);
  if (unused) RemoveSecret(kConnections, *unused);
  state.ClearTraces();
}

}  // namespace

void SaveConfig(const fs::path& root, const DeviceConfig& config) {
  if (!KeepsSecrets()) {
    throw std::runtime_error(
        Tr("There is no lasting place here for the key to the notes. Start "
           "Mandu'a with its own commands"));
  }
  Keep(root, config, false);
}

void ForgetConnection(const fs::path& root) {
  State state(root);
  // If this ends before they are removed, nothing leads to them.
  const auto [connection, device] = state.Disconnect();
  if (!connection.empty()) RemoveSecret(kConnections, connection);
  if (!device.empty()) RemoveSecret(kDeviceKeys, device);
  state.ClearTraces();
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
  std::optional<DeviceConfig> before;
  {
    State state(root);
    const auto vault = state.Setting("vault_id");
    if (!vault) return std::nullopt;
    // As earlier versions kept it. Read before looking for the new place:
    // another program may be moving it, and neither would be found the other
    // way round.
    const auto url = state.Setting("url");
    const auto token = state.Setting("token");
    const auto key = state.Setting("key");
    const auto allow_http = state.Setting("allow_http");
    const auto fingerprint = state.Setting("fingerprint");
    if (const auto name = state.Setting("connection")) {
      state.ClearTraces();
      auto config = ReadSecrets(*name);
      if (config && config->key.vault_id != *vault) return std::nullopt;
      return config;
    }
    if (!url || !token || !key) return std::nullopt;
    before = DeviceConfig{
        {*url, *token, allow_http == "1", fingerprint.value_or("")},
        {*vault, *key}};
  }
  if (KeepsSecrets()) Keep(root, *before, true);
  return before;
}

}  // namespace mandua::sync
