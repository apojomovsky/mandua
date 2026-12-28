#include "mandua/sync/server_store.h"

#include <mutex>

#include "sqlite.h"

namespace mandua::sync {

struct ServerStore::Impl {
  std::mutex mutex;
  sql::Database database;

  // Files and records are kept alike, each in a table.
  std::vector<RemoteObject> List(const std::string& table);
  std::optional<Blob> Get(const std::string& table, std::string_view id);
  std::optional<std::int64_t> Put(const std::string& table, std::string_view id,
                                  std::int64_t base, std::string_view data);
};

ServerStore::ServerStore(const std::filesystem::path& database)
    : impl_(new Impl{{}, sql::Open(database)}) {
  std::filesystem::permissions(
      database,
      std::filesystem::perms::owner_read | std::filesystem::perms::owner_write);
  // A backup may be reading it.
  sqlite3_busy_timeout(impl_->database.get(), 5000);
  // An acknowledged upload must survive a power cut.
  sql::Execute(impl_->database.get(),
               "PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL;"
               "CREATE TABLE IF NOT EXISTS vault("
               "one INTEGER PRIMARY KEY CHECK (one = 1), id BLOB, salt BLOB, "
               "operations INTEGER, memory INTEGER, passphrase BLOB, "
               "recovery BLOB);"
               "CREATE TABLE IF NOT EXISTS objects("
               "id TEXT PRIMARY KEY, revision INTEGER NOT NULL UNIQUE, "
               "data BLOB NOT NULL);"
               "CREATE TABLE IF NOT EXISTS records("
               "id TEXT PRIMARY KEY, revision INTEGER NOT NULL UNIQUE, "
               "data BLOB NOT NULL);"
               "CREATE TABLE IF NOT EXISTS identity("
               "one INTEGER PRIMARY KEY CHECK (one = 1), token TEXT NOT NULL, "
               "key BLOB NOT NULL, certificate BLOB NOT NULL)");
}

ServerStore::~ServerStore() = default;

Identity ServerStore::GetIdentity() {
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  Identity identity;
  sql::Transaction(database, [&] {
    const auto query =
        sql::Prepare(database, "SELECT token, key, certificate FROM identity");
    if (sql::Step(database, query.get())) {
      identity = {sql::Column(query.get(), 0), sql::Column(query.get(), 1),
                  sql::Column(query.get(), 2)};
      return;
    }
    identity = NewIdentity();
    const auto insert =
        sql::Prepare(database, "INSERT INTO identity VALUES(1, ?, ?, ?)");
    sql::Bind(database, insert.get(), 1, identity.token);
    sql::BindBlob(database, insert.get(), 2, identity.key);
    sql::BindBlob(database, insert.get(), 3, identity.certificate);
    sql::Run(database, insert.get());
  });
  return identity;
}

std::optional<VaultRecord> ServerStore::Vault() {
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  const auto query = sql::Prepare(database,
                                  "SELECT id, salt, operations, memory, "
                                  "passphrase, recovery FROM vault");
  if (!sql::Step(database, query.get())) return std::nullopt;
  return VaultRecord{
      sql::Column(query.get(), 0),
      sql::Column(query.get(), 1),
      static_cast<std::uint64_t>(sqlite3_column_int64(query.get(), 2)),
      static_cast<std::uint64_t>(sqlite3_column_int64(query.get(), 3)),
      sql::Column(query.get(), 4),
      sql::Column(query.get(), 5)};
}

bool ServerStore::CreateVault(const VaultRecord& vault) {
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  const auto insert = sql::Prepare(
      database, "INSERT OR IGNORE INTO vault VALUES(1, ?, ?, ?, ?, ?, ?)");
  sql::BindBlob(database, insert.get(), 1, vault.id);
  sql::BindBlob(database, insert.get(), 2, vault.salt);
  sql::Bind(database, insert.get(), 3,
            static_cast<sqlite3_int64>(vault.operations));
  sql::Bind(database, insert.get(), 4,
            static_cast<sqlite3_int64>(vault.memory));
  sql::BindBlob(database, insert.get(), 5, vault.passphrase_wrap);
  sql::BindBlob(database, insert.get(), 6, vault.recovery_wrap);
  sql::Run(database, insert.get());
  return sqlite3_changes(database) == 1;
}

std::vector<RemoteObject> ServerStore::Impl::List(const std::string& table) {
  const std::lock_guard lock(mutex);
  auto* open = database.get();
  const auto query = sql::Prepare(
      open,
      ("SELECT id, revision FROM " + table + " ORDER BY revision").c_str());
  std::vector<RemoteObject> objects;
  while (sql::Step(open, query.get())) {
    objects.push_back(
        {sql::Column(query.get(), 0), sqlite3_column_int64(query.get(), 1)});
  }
  return objects;
}

std::optional<Blob> ServerStore::Impl::Get(const std::string& table,
                                           std::string_view id) {
  const std::lock_guard lock(mutex);
  auto* open = database.get();
  const auto query = sql::Prepare(
      open, ("SELECT revision, data FROM " + table + " WHERE id = ?").c_str());
  sql::Bind(open, query.get(), 1, id);
  if (!sql::Step(open, query.get())) return std::nullopt;
  return Blob{sqlite3_column_int64(query.get(), 0),
              sql::Column(query.get(), 1)};
}

std::optional<std::int64_t> ServerStore::Impl::Put(const std::string& table,
                                                   std::string_view id,
                                                   std::int64_t base,
                                                   std::string_view data) {
  const std::lock_guard lock(mutex);
  auto* open = database.get();
  std::optional<std::int64_t> revision;
  sql::Transaction(open, [&] {
    const auto current = sql::Prepare(
        open, ("SELECT revision FROM " + table + " WHERE id = ?").c_str());
    sql::Bind(open, current.get(), 1, id);
    const std::int64_t found = sql::Step(open, current.get())
                                   ? sqlite3_column_int64(current.get(), 0)
                                   : 0;
    if (found != base) return;
    // Objects are never removed, so the highest revision only grows. The user
    // version is the revision a restored backup continues from.
    const auto last = sql::Prepare(
        open, ("SELECT MAX(COALESCE(MAX(revision), 0), "
               "(SELECT user_version FROM pragma_user_version)) + 1 FROM " +
               table)
                  .c_str());
    sql::Step(open, last.get());
    revision = sqlite3_column_int64(last.get(), 0);
    const auto write = sql::Prepare(
        open, ("INSERT OR REPLACE INTO " + table + " VALUES(?, ?, ?)").c_str());
    sql::Bind(open, write.get(), 1, id);
    sql::Bind(open, write.get(), 2, static_cast<sqlite3_int64>(*revision));
    sql::BindBlob(open, write.get(), 3, data);
    sql::Run(open, write.get());
  });
  return revision;
}

std::vector<RemoteObject> ServerStore::List() {
  return impl_->List("objects");
}

std::optional<Blob> ServerStore::Get(std::string_view id) {
  return impl_->Get("objects", id);
}

std::optional<std::int64_t> ServerStore::Put(std::string_view id,
                                             std::int64_t base,
                                             std::string_view data) {
  return impl_->Put("objects", id, base, data);
}

std::optional<std::vector<RemoteObject>> ServerStore::ListRecords() {
  return impl_->List("records");
}

std::optional<Blob> ServerStore::GetRecord(std::string_view id) {
  return impl_->Get("records", id);
}

std::optional<std::int64_t> ServerStore::PutRecord(std::string_view id,
                                                   std::int64_t base,
                                                   std::string_view data) {
  return impl_->Put("records", id, base, data);
}

}  // namespace mandua::sync
