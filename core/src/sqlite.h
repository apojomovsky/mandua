#pragma once

#include <sqlite3.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace mandua::sql {

using Database = std::unique_ptr<sqlite3, decltype(&sqlite3_close)>;
using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

[[noreturn]] inline void Fail(sqlite3* database, std::string_view operation) {
  throw std::runtime_error(std::string(operation) + ": " +
                           sqlite3_errmsg(database));
}

inline Database Open(const std::filesystem::path& path) {
  if (!path.parent_path().empty())
    std::filesystem::create_directories(path.parent_path());
  const auto utf8 = path.u8string();
  const std::string filename(utf8.begin(), utf8.end());
  sqlite3* opened = nullptr;
  const int result =
      sqlite3_open_v2(filename.c_str(), &opened,
                      SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
  Database database(opened, sqlite3_close);
  if (result != SQLITE_OK) {
    if (opened) Fail(opened, "Cannot open database");
    throw std::runtime_error("Cannot allocate SQLite connection");
  }
  return database;
}

inline void Execute(sqlite3* database, const char* text) {
  if (sqlite3_exec(database, text, nullptr, nullptr, nullptr) != SQLITE_OK)
    Fail(database, "SQLite operation failed");
}

inline Statement Prepare(sqlite3* database, const char* text) {
  sqlite3_stmt* statement = nullptr;
  if (sqlite3_prepare_v2(database, text, -1, &statement, nullptr) != SQLITE_OK)
    Fail(database, "Cannot prepare SQLite statement");
  return Statement(statement, sqlite3_finalize);
}

inline void Bind(sqlite3* database, sqlite3_stmt* statement, int position,
                 std::string_view value) {
  // A null pointer would bind NULL rather than an empty string.
  if (sqlite3_bind_text64(statement, position, value.data() ? value.data() : "",
                          value.size(), SQLITE_TRANSIENT,
                          SQLITE_UTF8) != SQLITE_OK)
    Fail(database, "Cannot bind SQLite value");
}

inline void Bind(sqlite3* database, sqlite3_stmt* statement, int position,
                 sqlite3_int64 value) {
  if (sqlite3_bind_int64(statement, position, value) != SQLITE_OK)
    Fail(database, "Cannot bind SQLite value");
}

inline void BindBlob(sqlite3* database, sqlite3_stmt* statement, int position,
                     std::string_view value) {
  if (sqlite3_bind_blob64(statement, position, value.data() ? value.data() : "",
                          value.size(), SQLITE_TRANSIENT) != SQLITE_OK)
    Fail(database, "Cannot bind SQLite value");
}

// Reads a text or blob column as bytes.
inline std::string Column(sqlite3_stmt* statement, int column) {
  const auto* bytes =
      static_cast<const char*>(sqlite3_column_blob(statement, column));
  return bytes ? std::string(bytes, sqlite3_column_bytes(statement, column))
               : std::string();
}

// Advances a query; false when there are no more rows.
inline bool Step(sqlite3* database, sqlite3_stmt* statement) {
  const int result = sqlite3_step(statement);
  if (result != SQLITE_ROW && result != SQLITE_DONE)
    Fail(database, "Cannot read database");
  return result == SQLITE_ROW;
}

// Runs a statement that returns no rows and makes it ready for reuse.
inline void Run(sqlite3* database, sqlite3_stmt* statement) {
  if (sqlite3_step(statement) != SQLITE_DONE)
    Fail(database, "Cannot update database");
  if (sqlite3_reset(statement) != SQLITE_OK ||
      sqlite3_clear_bindings(statement) != SQLITE_OK)
    Fail(database, "Cannot reset statement");
}

template <typename Work>
void Transaction(sqlite3* database, Work work) {
  Execute(database, "BEGIN IMMEDIATE");
  try {
    work();
    Execute(database, "COMMIT");
  } catch (...) {
    if (!sqlite3_get_autocommit(database)) {
      sqlite3_exec(database, "ROLLBACK", nullptr, nullptr, nullptr);
    }
    throw;
  }
}

}  // namespace mandua::sql
