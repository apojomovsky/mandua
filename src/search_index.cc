#include "mandua/search_index.h"

#include <sqlite3.h>

#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "mandua/markdown_store.h"

namespace mandua {
namespace {

using Database = std::unique_ptr<sqlite3, decltype(&sqlite3_close)>;
using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

[[noreturn]] void Fail(sqlite3* database, std::string_view operation) {
  throw std::runtime_error(std::string(operation) + ": " +
                           sqlite3_errmsg(database));
}

void Execute(sqlite3* database, const char* sql) {
  if (sqlite3_exec(database, sql, nullptr, nullptr, nullptr) != SQLITE_OK)
    Fail(database, "SQLite operation failed");
}

Statement Prepare(sqlite3* database, const char* sql) {
  sqlite3_stmt* statement = nullptr;
  if (sqlite3_prepare_v2(database, sql, -1, &statement, nullptr) != SQLITE_OK)
    Fail(database, "Cannot prepare SQLite statement");
  return Statement(statement, sqlite3_finalize);
}

void Bind(sqlite3* database, sqlite3_stmt* statement, int position,
          std::string_view value) {
  if (sqlite3_bind_text64(statement, position, value.data(), value.size(),
                          SQLITE_TRANSIENT, SQLITE_UTF8) != SQLITE_OK)
    Fail(database, "Cannot bind SQLite value");
}

std::string LiteralPhrase(std::string_view phrase) {
  std::string quoted = "\"";
  for (const char c : phrase) {
    if (c == '"') quoted += '"';
    quoted += c;
  }
  quoted += "\"*";
  return quoted;
}

}  // namespace

struct SearchIndex::Impl {
  explicit Impl(const std::filesystem::path& path)
      : database(nullptr, sqlite3_close) {
    if (!path.parent_path().empty())
      std::filesystem::create_directories(path.parent_path());
    const auto utf8 = path.u8string();
    const std::string filename(utf8.begin(), utf8.end());
    sqlite3* opened = nullptr;
    const int result =
        sqlite3_open_v2(filename.c_str(), &opened,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    database.reset(opened);
    if (result != SQLITE_OK) {
      if (opened) Fail(opened, "Cannot open search index");
      throw std::runtime_error("Cannot allocate SQLite connection");
    }
    // The apps and the MCP server may index the same notes at once.
    sqlite3_busy_timeout(database.get(), 5000);
    Execute(database.get(),
            "CREATE VIRTUAL TABLE IF NOT EXISTS notes USING fts5("
            "id UNINDEXED, body, tokenize='unicode61 remove_diacritics 2')");
  }

  Database database;
};

SearchIndex::SearchIndex(const std::filesystem::path& database)
    : impl_(std::make_unique<Impl>(database)) {}

SearchIndex::~SearchIndex() = default;

void SearchIndex::Refresh(const MarkdownStore& store) {
  sqlite3* database = impl_->database.get();
  Execute(database, "BEGIN IMMEDIATE");
  try {
    Execute(database, "DELETE FROM notes");
    auto insert = Prepare(database, "INSERT INTO notes(id, body) VALUES(?, ?)");
    for (const auto& id : store.List()) {
      const auto contents = store.Read(id);
      if (!contents)
        throw std::runtime_error("Note disappeared during indexing: " + id);
      Bind(database, insert.get(), 1, id);
      Bind(database, insert.get(), 2, *contents);
      if (sqlite3_step(insert.get()) != SQLITE_DONE)
        Fail(database, "Cannot index note");
      if (sqlite3_reset(insert.get()) != SQLITE_OK ||
          sqlite3_clear_bindings(insert.get()) != SQLITE_OK)
        Fail(database, "Cannot reset index statement");
    }
    Execute(database, "COMMIT");
  } catch (...) {
    if (!sqlite3_get_autocommit(database)) {
      try {
        Execute(database, "ROLLBACK");
      } catch (const std::exception& error) {
        std::throw_with_nested(std::runtime_error(
            "Cannot roll back index refresh: " + std::string(error.what())));
      }
    }
    throw;
  }
}

std::vector<std::string> SearchIndex::Search(std::string_view phrase) const {
  if (phrase.empty()) return {};
  sqlite3* database = impl_->database.get();
  auto query =
      Prepare(database, "SELECT id FROM notes WHERE notes MATCH ? ORDER BY id");
  const auto literal = LiteralPhrase(phrase);
  Bind(database, query.get(), 1, literal);
  std::vector<std::string> results;
  int result = SQLITE_OK;
  while ((result = sqlite3_step(query.get())) == SQLITE_ROW) {
    const auto* id =
        reinterpret_cast<const char*>(sqlite3_column_text(query.get(), 0));
    if (!id) throw std::runtime_error("Search index contains an invalid ID");
    results.emplace_back(id, sqlite3_column_bytes(query.get(), 0));
  }
  if (result != SQLITE_DONE) Fail(database, "Cannot search index");
  return results;
}

}  // namespace mandua
