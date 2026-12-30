#pragma once

#include <filesystem>
#include <string>

#include "sqlite.h"
#include "sync/crypto.h"
#include "test_server.h"

/** @brief Opens a database that a server here has open too.
 *
 * The tests have another copy of SQLite than the library that they test. On
 * closing, it would not notice the server, and would take its journal away.
 * @param database Data of the server.
 * @return Connection that leaves the journal.
 */
inline mandua::sql::Database OpenBeside(const std::filesystem::path& database) {
  auto open = mandua::sql::Open(database);
  if (sqlite3_db_config(open.get(), SQLITE_DBCONFIG_NO_CKPT_ON_CLOSE, 1,
                        nullptr) != SQLITE_OK) {
    mandua::sql::Fail(open.get(), "Cannot leave the journal");
  }
  return open;
}

/** @brief Lets a device in without a passphrase, for tests of something else.
 * It is not in the list of devices, and any removal takes it out.
 * @param database Data of the server.
 * @param credential Secret that it presents.
 */
inline void LetIn(const std::filesystem::path& database,
                  const std::string& credential) {
  const auto open = OpenBeside(database);
  const auto write = mandua::sql::Prepare(
      open.get(),
      "INSERT INTO devices(id, credential, change, membership) "
      "VALUES('a-device', ?, '', 'of a test')");
  mandua::sql::BindBlob(open.get(), write.get(), 1,
                        mandua::sync::Hash(credential, {}));
  mandua::sql::Run(open.get(), write.get());
}

/** @brief A server where the device of Access is in already. */
struct KnownServer : TestServer {
  KnownServer() { LetIn(directory.Path() / "server.sqlite", kCredential); }
};
