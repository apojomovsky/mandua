#include "mandua/sync/server_store.h"

#include <sodium.h>

#include <chrono>
#include <mutex>
#include <sstream>
#include <stdexcept>

#include "mandua/language.h"
#include "mandua/sync/vault.h"

#include "sqlite.h"
#include "sync/changes.h"
#include "sync/crypto.h"
#include "sync/membership.h"
#include "sync/reach.h"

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

std::optional<VaultRecord> ReadVault(sqlite3* database) {
  const auto query =
      sql::Prepare(database,
                   "SELECT id, salt, operations, memory, passphrase, recovery, "
                   "lock, joining FROM vault");
  if (!sql::Step(database, query.get())) return std::nullopt;
  return VaultRecord{
      sql::Column(query.get(), 0),
      sql::Column(query.get(), 1),
      static_cast<std::uint64_t>(sqlite3_column_int64(query.get(), 2)),
      static_cast<std::uint64_t>(sqlite3_column_int64(query.get(), 3)),
      sql::Column(query.get(), 4),
      sql::Column(query.get(), 5),
      sql::Column(query.get(), 6),
      sql::Column(query.get(), 7)};
}

// Why a device is out; empty if it is in, or not known.
std::string RemovedBy(sqlite3* database, std::string_view id) {
  const auto query =
      sql::Prepare(database, "SELECT change FROM devices WHERE id = ?");
  sql::Bind(database, query.get(), 1, id);
  return sql::Step(database, query.get()) ? sql::Column(query.get(), 0) : "";
}

void Write(sqlite3* database, std::string_view id, std::string_view credential,
           std::string_view change, std::string_view membership) {
  // One that came before version 0.1.1 may present the same secret.
  const auto before = sql::Prepare(
      database, "DELETE FROM devices WHERE credential = ? AND membership = ''");
  sql::BindBlob(database, before.get(), 1, credential);
  sql::Run(database, before.get());
  const auto write = sql::Prepare(
      database,
      "INSERT INTO devices(id, credential, change, membership) "
      "VALUES(?, ?, ?, ?) ON CONFLICT(id) DO UPDATE SET credential = "
      "excluded.credential, change = excluded.change, "
      "membership = excluded.membership");
  sql::Bind(database, write.get(), 1, id);
  sql::BindBlob(database, write.get(), 2, credential);
  sql::Bind(database, write.get(), 3, change);
  sql::Bind(database, write.get(), 4, membership);
  sql::Run(database, write.get());
}

// False if it was removed. Inside a transaction.
bool Admit(sqlite3* database, std::string_view membership,
           std::string_view credential) {
  const auto vault = ReadVault(database);
  const auto member =
      vault ? ReadMembership(vault->joining, vault->id, membership)
            : std::nullopt;
  if (!member || member->receiving.empty() ||
      member->credential != Hash(credential, {})) {
    throw std::invalid_argument("not let in by somebody with the passphrase");
  }
  if (!RemovedBy(database, member->id).empty()) return false;
  Write(database, member->id, member->credential, "", membership);
  return true;
}

std::vector<std::string> ReadChanges(sqlite3* database) {
  const auto query =
      sql::Prepare(database, "SELECT change FROM changes ORDER BY number");
  std::vector<std::string> changes;
  while (sql::Step(database, query.get())) {
    changes.push_back(sql::Column(query.get(), 0));
  }
  return changes;
}

std::vector<std::string> ReadMembers(sqlite3* database) {
  const auto query = sql::Prepare(database,
                                  "SELECT membership FROM devices WHERE "
                                  "change = '' AND membership != ''");
  std::vector<std::string> members;
  while (sql::Step(database, query.get())) {
    members.push_back(sql::Column(query.get(), 0));
  }
  return members;
}

// Whether a device in may have asked for it. Every device gets all changes and
// keeps them for ever, so none is larger than it has to be, and there are no
// more than devices to remove.
bool IsReasonable(sqlite3* database, const ChangeFacts& facts,
                  std::size_t size) {
  constexpr std::size_t least = 4096;
  constexpr std::size_t each = 6144;
  constexpr std::size_t earlier = 128;
  if (size > least + each * facts.stay.size() + earlier * facts.number) {
    return false;
  }
  // Signed by who gave the passphrase, it may be only for a new key.
  if (facts.removed.empty()) return facts.by.empty();
  const auto known =
      sql::Prepare(database, "SELECT 1 FROM devices WHERE id = ?");
  sql::Bind(database, known.get(), 1, facts.removed);
  if (sql::Step(database, known.get())) return true;
  // A backup does not know those that came later.
  constexpr int most = 32;
  const auto unknown = sql::Prepare(
      database, "SELECT COUNT(*) FROM devices WHERE membership = 'unknown'");
  sql::Step(database, unknown.get());
  return sqlite3_column_int(unknown.get(), 0) < most;
}

}  // namespace

struct ServerStore::Impl {
  std::mutex mutex;
  // Revisions given from now on are later than this one.
  std::int64_t start = 0;
  // Sealed to the lock for whoever has to prove that it can open it. It proves
  // one key, so it can be the same for all.
  const std::string challenge;
  sql::Database database;

  // Files and records are kept alike, each in a table.
  std::vector<RemoteObject> List(const std::string& table);
  std::optional<Blob> Get(const std::string& table, std::string_view id);
  std::optional<std::int64_t> Put(const std::string& table, std::string_view id,
                                  std::int64_t base, std::string_view data);
};

ServerStore::ServerStore(const std::filesystem::path& database)
    : impl_(new Impl{{}, 0, RandomBytes(32), sql::Open(database)}) {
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
               // From before version 0.1.0: it opened with what removed devices
               // know.
               "DROP TABLE IF EXISTS vault_before;"
               // The revision that a restored backup continues from.
               // One row once somebody chose, with an address in each line.
               "CREATE TABLE IF NOT EXISTS relays("
               "one INTEGER PRIMARY KEY CHECK (one = 1), "
               "addresses TEXT NOT NULL);"
               "CREATE TABLE IF NOT EXISTS restored("
               "one INTEGER PRIMARY KEY CHECK (one = 1), "
               "revision INTEGER NOT NULL)");
  // A database that was copied back by hand would give again the revisions
  // that it gave since, to something else. The clock is past all of those.
  const auto start = sql::Prepare(
      impl_->database.get(),
      "SELECT MAX(?, COALESCE((SELECT revision FROM restored), 0), "
      "(SELECT user_version FROM pragma_user_version))");
  sql::Bind(impl_->database.get(), start.get(), 1,
            static_cast<sqlite3_int64>(
                std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::system_clock::now().time_since_epoch())
                    .count()));
  sql::Step(impl_->database.get(), start.get());
  impl_->start = sqlite3_column_int64(start.get(), 0);
  const auto add = [this](const std::string& table, const std::string& name) {
    const auto column =
        sql::Prepare(impl_->database.get(),
                     "SELECT 1 FROM pragma_table_info(?) WHERE name = ?");
    sql::Bind(impl_->database.get(), column.get(), 1, table);
    sql::Bind(impl_->database.get(), column.get(), 2, name);
    if (sql::Step(impl_->database.get(), column.get())) return;
    sql::Execute(impl_->database.get(),
                 ("ALTER TABLE " + table + " ADD COLUMN " + name +
                  " TEXT NOT NULL DEFAULT ''")
                     .c_str());
  };
  add("vault", "lock");
  add("vault", "joining");
  add("devices", "membership");
  // No key can be sealed to those of version 0.1.1, so they have to give the
  // passphrase, as those without a membership.
  sql::Transaction(impl_->database.get(), [this] {
    auto* database = impl_->database.get();
    const auto vault = ReadVault(database);
    if (!vault) return;
    for (const auto& text : ReadMembers(database)) {
      const auto member = ReadMembership(vault->joining, vault->id, text);
      if (member && !member->receiving.empty()) continue;
      const auto outdated = sql::Prepare(
          database, "UPDATE devices SET membership = '' WHERE membership = ?");
      sql::Bind(database, outdated.get(), 1, text);
      sql::Run(database, outdated.get());
    }
  });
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
  return ReadVault(impl_->database.get());
}

bool ServerStore::CreateVault(const VaultRecord& vault) {
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  const auto insert = sql::Prepare(
      database,
      "INSERT OR IGNORE INTO vault(one, id, salt, operations, memory, "
      "passphrase, recovery, lock, joining) VALUES(1, ?, ?, ?, ?, ?, ?, ?, ?)");
  sql::BindBlob(database, insert.get(), 1, vault.id);
  sql::BindBlob(database, insert.get(), 2, vault.salt);
  sql::Bind(database, insert.get(), 3,
            static_cast<sqlite3_int64>(vault.operations));
  sql::Bind(database, insert.get(), 4,
            static_cast<sqlite3_int64>(vault.memory));
  sql::BindBlob(database, insert.get(), 5, vault.passphrase_wrap);
  sql::BindBlob(database, insert.get(), 6, vault.recovery_wrap);
  sql::BindBlob(database, insert.get(), 7, vault.lock);
  sql::BindBlob(database, insert.get(), 8, vault.joining);
  sql::Run(database, insert.get());
  return sqlite3_changes(database) == 1;
}

std::string ServerStore::Challenge() {
  const auto vault = Vault();
  // Only one of version 0.1.0 has to be told who lets devices in.
  return vault && vault->joining.empty()
             ? EarlierSealTo(vault->lock, impl_->challenge)
             : std::string();
}

bool ServerStore::SetJoining(std::string_view joining, std::string_view proof) {
  const auto expected = Hash(joining, impl_->challenge);
  if (proof.size() != expected.size() ||
      sodium_memcmp(proof.data(), expected.data(), expected.size()) != 0) {
    return false;
  }
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  const auto write = sql::Prepare(
      database, "UPDATE vault SET joining = ? WHERE length(joining) = 0");
  sql::BindBlob(database, write.get(), 1, joining);
  sql::Run(database, write.get());
  const auto vault = ReadVault(database);
  return vault && vault->joining == joining;
}

std::vector<std::string> ServerStore::Changes() {
  const std::lock_guard lock(impl_->mutex);
  return ReadChanges(impl_->database.get());
}

std::vector<std::string> ServerStore::Members() {
  const std::lock_guard lock(impl_->mutex);
  return ReadMembers(impl_->database.get());
}

bool ServerStore::PutChange(std::string_view change, bool all) {
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  bool stored = false;
  sql::Transaction(database, [&] {
    const auto vault = ReadVault(database);
    if (!vault) return;
    // One of an earlier form is refused, also if it comes back after restoring
    // a backup: any device in could make one that nobody takes.
    const auto facts = ReadChange(vault->id, vault->joining, change);
    if (!facts || facts->earlier) return;
    const auto changes = ReadChanges(database);
    if (facts->number != LatestKey(database) + 1 ||
        changes.size() + 2 != facts->number ||
        facts->before != ChangeHash(changes.empty() ? "" : changes.back()) ||
        !IsReasonable(database, *facts, change.size())) {
      return;
    }
    for (const auto& [id, membership] : facts->stay) {
      if (!RemovedBy(database, id).empty()) return;
    }
    std::vector<Membership> forgotten;
    for (const auto& text : ReadMembers(database)) {
      const auto member = ReadMembership(vault->joining, vault->id, text);
      if (!member || facts->stay.contains(member->id)) continue;
      if (all && member->id != facts->removed) return;
      forgotten.push_back(*member);
    }
    const auto write =
        sql::Prepare(database, "INSERT INTO changes VALUES(?, ?)");
    sql::Bind(database, write.get(), 1,
              static_cast<sqlite3_int64>(facts->number));
    sql::Bind(database, write.get(), 2, change);
    sql::Run(database, write.get());
    for (const auto& member : forgotten) {
      Write(database, member.id, member.credential, change, "removed");
    }
    // Also if it is not known here, so that it never comes back.
    if (!facts->removed.empty() &&
        RemovedBy(database, facts->removed).empty()) {
      Write(database, facts->removed, RandomBytes(32), change, "unknown");
    }
    // A backup may not know those that came later.
    for (const auto& [id, membership] : facts->stay) {
      const auto member = ReadMembership(vault->joining, vault->id, membership);
      if (member) Write(database, id, member->credential, "", membership);
    }
    // Whoever removes one does not see those that were not updated, so they
    // have to come again. Repairing a key, which nobody asked for, spares them.
    if (!facts->by.empty()) {
      sql::Execute(database,
                   "DELETE FROM devices WHERE change = '' AND membership = ''");
    }
    // The one that was removed may have made some.
    sql::Execute(database, "DELETE FROM invitations");
    stored = true;
  });
  return stored;
}

std::optional<std::vector<std::string>> ServerStore::Relays() {
  const std::lock_guard lock(impl_->mutex);
  const auto query =
      sql::Prepare(impl_->database.get(), "SELECT addresses FROM relays");
  if (!sql::Step(impl_->database.get(), query.get())) return std::nullopt;
  std::istringstream lines(sql::Column(query.get(), 0));
  std::vector<std::string> relays;
  for (std::string line; std::getline(lines, line);) relays.push_back(line);
  return relays;
}

void ServerStore::KeepRelays(const std::vector<std::string>& relays) {
  if (!AreRelays(relays)) throw std::invalid_argument("not relays");
  std::string lines;
  for (const auto& relay : relays) lines += relay + '\n';
  const std::lock_guard lock(impl_->mutex);
  const auto write = sql::Prepare(impl_->database.get(),
                                  "INSERT OR REPLACE INTO relays VALUES(1, ?)");
  sql::Bind(impl_->database.get(), write.get(), 1, lines);
  sql::Run(impl_->database.get(), write.get());
}

bool ServerStore::Join(std::string_view membership,
                       std::string_view credential) {
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  bool joined = false;
  sql::Transaction(database, [&] {
    joined = Admit(database, membership, credential);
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
  const auto device = sql::Prepare(
      database, "SELECT change, membership FROM devices WHERE credential = ?");
  sql::BindBlob(database, device.get(), 1, hash);
  if (sql::Step(database, device.get())) {
    auto change = sql::Column(device.get(), 0);
    if (change.empty()) {
      return {sql::Column(device.get(), 1).empty() ? Guest::kOutdated
                                                   : Guest::kDevice};
    }
    return {Guest::kRemoved, std::move(change)};
  }
  const auto invited = sql::Prepare(
      database,
      "SELECT 1 FROM invitations WHERE secret = ? AND expires > ? AND "
      "used_by = ''");
  sql::BindBlob(database, invited.get(), 1, hash);
  sql::Bind(database, invited.get(), 2, Now());
  return {sql::Step(database, invited.get()) ? Guest::kInvited
                                             : Guest::kNobody};
}

std::optional<bool> ServerStore::Redeem(std::string_view invitation,
                                        std::string_view membership,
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
        Hex(Hash(std::string(membership) + ' ' + std::string(credential), {}));
    const auto used_by = sql::Column(query.get(), 0);
    if (!used_by.empty() && used_by != user) return;
    joined = Admit(database, membership, credential);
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
    if (KeyNumberOf(data) != LatestKey(open)) {
      throw KeysChanged(Tr("A device was removed; synchronize again"));
    }
    // Objects are never removed, so the highest revision only grows.
    const auto last = sql::Prepare(
        open, ("SELECT MAX(COALESCE(MAX(revision), 0), ?) + 1 FROM " + table)
                  .c_str());
    sql::Bind(open, last.get(), 1, static_cast<sqlite3_int64>(start));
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

std::optional<std::int64_t> ServerStore::ShowAgain(std::string_view id,
                                                   std::int64_t base) {
  const std::lock_guard lock(impl_->mutex);
  auto* database = impl_->database.get();
  std::optional<std::int64_t> revision;
  sql::Transaction(database, [&] {
    const auto next = sql::Prepare(
        database, "SELECT MAX(COALESCE(MAX(revision), 0), ?) + 1 FROM objects");
    sql::Bind(database, next.get(), 1,
              static_cast<sqlite3_int64>(impl_->start));
    sql::Step(database, next.get());
    const auto given = sqlite3_column_int64(next.get(), 0);
    const auto write = sql::Prepare(
        database,
        "UPDATE objects SET revision = ? WHERE id = ? AND revision = ?");
    sql::Bind(database, write.get(), 1, given);
    sql::Bind(database, write.get(), 2, id);
    sql::Bind(database, write.get(), 3, static_cast<sqlite3_int64>(base));
    sql::Run(database, write.get());
    if (sqlite3_changes(database) == 1) revision = given;
  });
  return revision;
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
