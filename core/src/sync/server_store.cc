#include "mandua/sync/server_store.h"

#include <chrono>
#include <mutex>
#include <stdexcept>

#include "mandua/language.h"
#include "mandua/sync/vault.h"

#include "sqlite.h"
#include "sync/changes.h"
#include "sync/crypto.h"

namespace mandua::sync {
namespace {

constexpr auto kInvitationLasts = std::chrono::hours(24);

sqlite3_int64 Now() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

std::uint32_t LatestKey(sqlite3* database) {
  const auto query =
      sql::Prepare(database, "SELECT COALESCE(MAX(number), 1) FROM changes");
  sql::Step(database, query.get());
  return static_cast<std::uint32_t>(sqlite3_column_int64(query.get(), 0));
}

// False if it was removed. Inside a transaction.
bool Admit(sqlite3* database, std::string_view id,
           std::string_view credential) {
  const auto query =
      sql::Prepare(database, "SELECT change FROM devices WHERE id = ?");
  sql::Bind(database, query.get(), 1, id);
  if (sql::Step(database, query.get()) &&
      !sql::Column(query.get(), 0).empty()) {
    return false;
  }
  const auto write =
      sql::Prepare(database, "INSERT OR REPLACE INTO devices VALUES(?, ?, '')");
  sql::Bind(database, write.get(), 1, id);
  sql::BindBlob(database, write.get(), 2, Hash(credential, {}));
  sql::Run(database, write.get());
  return true;
}

}  // namespace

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
               "key BLOB NOT NULL, certificate BLOB NOT NULL);"
               // Of credentials and invitations it has only the hash. A device
               // that was removed keeps its row, with what removed it.
               "CREATE TABLE IF NOT EXISTS devices("
               "id TEXT PRIMARY KEY, credential BLOB NOT NULL UNIQUE, "
               "change TEXT NOT NULL);"
               "CREATE TABLE IF NOT EXISTS invitations("
               "secret BLOB PRIMARY KEY, expires INTEGER NOT NULL, "
               "used_by TEXT NOT NULL);"
               "CREATE TABLE IF NOT EXISTS changes("
               "number INTEGER PRIMARY KEY, change TEXT NOT NULL);"
               // The vault as it was in the earlier form.
               "CREATE TABLE IF NOT EXISTS vault_before("
               "one INTEGER PRIMARY KEY CHECK (one = 1), id BLOB, salt BLOB, "
               "operations INTEGER, memory INTEGER, passphrase BLOB, "
               "recovery BLOB)");
  const auto column = sql::Prepare(
      impl_->database.get(),
      "SELECT 1 FROM pragma_table_info('vault') WHERE name = 'lock'");
  if (!sql::Step(impl_->database.get(), column.get())) {
    sql::Execute(impl_->database.get(),
                 "ALTER TABLE vault ADD COLUMN lock BLOB NOT NULL DEFAULT ''");
  }
}

ServerStore::~ServerStore() = default;

Identity ServerStore::GetIdentity() {
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  Identity identity;
  sql::Transaction(database, [&] {
    const auto query =
        sql::Prepare(database, "SELECT key, certificate FROM identity");
    if (sql::Step(database, query.get())) {
      identity = {sql::Column(query.get(), 0), sql::Column(query.get(), 1)};
      return;
    }
    identity = NewIdentity();
    // The token was the same for all devices, in earlier versions.
    const auto insert =
        sql::Prepare(database, "INSERT INTO identity VALUES(1, '', ?, ?)");
    sql::BindBlob(database, insert.get(), 1, identity.key);
    sql::BindBlob(database, insert.get(), 2, identity.certificate);
    sql::Run(database, insert.get());
  });
  return identity;
}

std::optional<VaultRecord> ServerStore::Vault() {
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  const auto query = sql::Prepare(database,
                                  "SELECT id, salt, operations, memory, "
                                  "passphrase, recovery, lock FROM vault");
  if (!sql::Step(database, query.get())) return std::nullopt;
  return VaultRecord{
      sql::Column(query.get(), 0),
      sql::Column(query.get(), 1),
      static_cast<std::uint64_t>(sqlite3_column_int64(query.get(), 2)),
      static_cast<std::uint64_t>(sqlite3_column_int64(query.get(), 3)),
      sql::Column(query.get(), 4),
      sql::Column(query.get(), 5),
      sql::Column(query.get(), 6)};
}

namespace {

// Whether there was none.
bool Insert(sqlite3* database, const VaultRecord& vault) {
  const auto insert = sql::Prepare(
      database, "INSERT OR IGNORE INTO vault VALUES(1, ?, ?, ?, ?, ?, ?, ?)");
  sql::BindBlob(database, insert.get(), 1, vault.id);
  sql::BindBlob(database, insert.get(), 2, vault.salt);
  sql::Bind(database, insert.get(), 3,
            static_cast<sqlite3_int64>(vault.operations));
  sql::Bind(database, insert.get(), 4,
            static_cast<sqlite3_int64>(vault.memory));
  sql::BindBlob(database, insert.get(), 5, vault.passphrase_wrap);
  sql::BindBlob(database, insert.get(), 6, vault.recovery_wrap);
  sql::BindBlob(database, insert.get(), 7, vault.lock);
  sql::Run(database, insert.get());
  return sqlite3_changes(database) == 1;
}

}  // namespace

bool ServerStore::CreateVault(const VaultRecord& vault) {
  const std::lock_guard lock(impl_->mutex);
  return Insert(impl_->database.get(), vault);
}

bool ServerStore::RenewVault(const VaultRecord& vault) {
  const auto before = Vault();
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  if (!before || before->id != vault.id || vault.lock.empty()) return false;
  bool renewed = false;
  sql::Transaction(database, [&] {
    const auto old =
        sql::Prepare(database, "SELECT 1 FROM vault WHERE length(lock) = 0");
    if (!sql::Step(database, old.get())) return;
    sql::Execute(database,
                 "INSERT OR REPLACE INTO vault_before SELECT one, id, salt, "
                 "operations, memory, passphrase, recovery FROM vault;"
                 "DELETE FROM vault");
    renewed = Insert(database, vault);
  });
  return renewed;
}

std::vector<std::string> ServerStore::Changes() {
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  const auto query =
      sql::Prepare(database, "SELECT change FROM changes ORDER BY number");
  std::vector<std::string> changes;
  while (sql::Step(database, query.get())) {
    changes.push_back(sql::Column(query.get(), 0));
  }
  return changes;
}

bool ServerStore::PutChange(std::string_view change) {
  const auto facts = ReadChange(change);
  if (!facts) return false;
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  bool stored = false;
  sql::Transaction(database, [&] {
    if (facts->number != LatestKey(database) + 1) return;
    const auto write =
        sql::Prepare(database, "INSERT INTO changes VALUES(?, ?)");
    sql::Bind(database, write.get(), 1,
              static_cast<sqlite3_int64>(facts->number));
    sql::Bind(database, write.get(), 2, change);
    sql::Run(database, write.get());
    const auto remove = sql::Prepare(
        database, "UPDATE devices SET change = ? WHERE id = ? AND change = ''");
    sql::Bind(database, remove.get(), 1, change);
    sql::Bind(database, remove.get(), 2, facts->removed);
    sql::Run(database, remove.get());
    // The one that was removed may have made some.
    sql::Execute(database, "DELETE FROM invitations");
    stored = true;
  });
  return stored;
}

bool ServerStore::Join(std::string_view id, std::string_view credential) {
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  bool joined = false;
  sql::Transaction(database, [&] {
    joined = Admit(database, id, credential);
  });
  return joined;
}

void ServerStore::Invite(std::string_view invitation) {
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  const auto now = Now();
  sql::Transaction(database, [&] {
    const auto old =
        sql::Prepare(database, "DELETE FROM invitations WHERE expires <= ?");
    sql::Bind(database, old.get(), 1, now);
    sql::Run(database, old.get());
    const auto write = sql::Prepare(
        database, "INSERT OR IGNORE INTO invitations VALUES(?, ?, '')");
    sql::BindBlob(database, write.get(), 1, Hash(invitation, {}));
    sql::Bind(database, write.get(), 2,
              now + std::chrono::seconds(kInvitationLasts).count());
    sql::Run(database, write.get());
  });
}

ServerStore::Known ServerStore::Recognize(std::string_view secret) {
  if (secret.empty()) return {};
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  const auto hash = Hash(secret, {});
  const auto device =
      sql::Prepare(database, "SELECT change FROM devices WHERE credential = ?");
  sql::BindBlob(database, device.get(), 1, hash);
  if (sql::Step(database, device.get())) {
    auto change = sql::Column(device.get(), 0);
    if (change.empty()) return {Guest::kDevice};
    return {Guest::kRemoved, std::move(change)};
  }
  const auto invited = sql::Prepare(
      database, "SELECT 1 FROM invitations WHERE secret = ? AND expires > ?");
  sql::BindBlob(database, invited.get(), 1, hash);
  sql::Bind(database, invited.get(), 2, Now());
  return {sql::Step(database, invited.get()) ? Guest::kInvited
                                             : Guest::kNobody};
}

std::optional<bool> ServerStore::Redeem(std::string_view invitation,
                                        std::string_view id,
                                        std::string_view credential) {
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  std::optional<bool> joined;
  sql::Transaction(database, [&] {
    const auto hash = Hash(invitation, {});
    // Whoever used it already may only repeat the very same.
    const auto query = sql::Prepare(
        database,
        "SELECT used_by FROM invitations WHERE secret = ? AND expires > ?");
    sql::BindBlob(database, query.get(), 1, hash);
    sql::Bind(database, query.get(), 2, Now());
    if (!sql::Step(database, query.get())) return;
    const auto user =
        Hex(Hash(std::string(id) + ' ' + std::string(credential), {}));
    const auto used_by = sql::Column(query.get(), 0);
    if (!used_by.empty() && used_by != user) return;
    joined = Admit(database, id, credential);
    if (!*joined) return;
    const auto use = sql::Prepare(
        database, "UPDATE invitations SET used_by = ? WHERE secret = ?");
    sql::Bind(database, use.get(), 1, user);
    sql::BindBlob(database, use.get(), 2, hash);
    sql::Run(database, use.get());
  });
  return joined;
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
    if (KeyNumberOf(data) < LatestKey(open)) {
      throw KeysChanged(Tr("A device was removed; synchronize again"));
    }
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
