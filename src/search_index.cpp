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

[[noreturn]] void fail(sqlite3* database, std::string_view operation) {
  throw std::runtime_error(std::string(operation) + ": " +
                           sqlite3_errmsg(database));
}

void execute(sqlite3* database, const char* sql) {
  if (sqlite3_exec(database, sql, nullptr, nullptr, nullptr) != SQLITE_OK)
    fail(database, "SQLite operation failed");
}

Statement prepare(sqlite3* database, const char* sql) {
  sqlite3_stmt* statement = nullptr;
  if (sqlite3_prepare_v2(database, sql, -1, &statement, nullptr) != SQLITE_OK)
    fail(database, "Cannot prepare SQLite statement");
  return Statement(statement, sqlite3_finalize);
}

void bind(sqlite3* database, sqlite3_stmt* statement, int position,
          std::string_view value) {
  if (sqlite3_bind_text64(statement, position, value.data(), value.size(),
                          SQLITE_TRANSIENT, SQLITE_UTF8) != SQLITE_OK)
    fail(database, "Cannot bind SQLite value");
}

std::string literal_phrase(std::string_view phrase) {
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
      if (opened) fail(opened, "Cannot open search index");
      throw std::runtime_error("Cannot allocate SQLite connection");
    }
    execute(database.get(),
            "CREATE VIRTUAL TABLE IF NOT EXISTS notes USING fts5("
            "id UNINDEXED, body, tokenize='unicode61 remove_diacritics 2')");
  }

  Database database;
};

SearchIndex::SearchIndex(const std::filesystem::path& database)
    : impl_(std::make_unique<Impl>(database)) {}

SearchIndex::~SearchIndex() = default;

void SearchIndex::refresh(const MarkdownStore& store) {
  sqlite3* database = impl_->database.get();
  execute(database, "BEGIN IMMEDIATE");
  try {
    execute(database, "DELETE FROM notes");
    auto insert = prepare(database, "INSERT INTO notes(id, body) VALUES(?, ?)");
    for (const auto& id : store.list()) {
      const auto contents = store.read(id);
      if (!contents)
        throw std::runtime_error("Note disappeared during indexing: " + id);
      bind(database, insert.get(), 1, id);
      bind(database, insert.get(), 2, *contents);
      if (sqlite3_step(insert.get()) != SQLITE_DONE)
        fail(database, "Cannot index note");
      if (sqlite3_reset(insert.get()) != SQLITE_OK ||
          sqlite3_clear_bindings(insert.get()) != SQLITE_OK)
        fail(database, "Cannot reset index statement");
    }
    execute(database, "COMMIT");
  } catch (...) {
    if (!sqlite3_get_autocommit(database)) {
      try {
        execute(database, "ROLLBACK");
      } catch (const std::exception& error) {
        std::throw_with_nested(std::runtime_error(
            "Cannot roll back index refresh: " + std::string(error.what())));
      }
    }
    throw;
  }
}

std::vector<std::string> SearchIndex::search(std::string_view phrase) const {
  if (phrase.empty()) return {};
  sqlite3* database = impl_->database.get();
  auto query =
      prepare(database, "SELECT id FROM notes WHERE notes MATCH ? ORDER BY id");
  const auto literal = literal_phrase(phrase);
  bind(database, query.get(), 1, literal);
  std::vector<std::string> results;
  int result = SQLITE_OK;
  while ((result = sqlite3_step(query.get())) == SQLITE_ROW) {
    const auto* id =
        reinterpret_cast<const char*>(sqlite3_column_text(query.get(), 0));
    if (!id) throw std::runtime_error("Search index contains an invalid ID");
    results.emplace_back(id, sqlite3_column_bytes(query.get(), 0));
  }
  if (result != SQLITE_DONE) fail(database, "Cannot search index");
  return results;
}

}  // namespace mandua
