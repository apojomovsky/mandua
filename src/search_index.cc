#include "mandua/search_index.h"

#include <sqlite3.h>

#include <chrono>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

#include "mandua/markdown_store.h"

#include "sqlite.h"

namespace mandua {
namespace {

using sql::Bind;
using sql::Execute;
using sql::Fail;
using sql::Prepare;
using sql::Run;
using sql::Transaction;

std::string LiteralPhrase(std::string_view phrase) {
  std::string quoted = "\"";
  for (const char c : phrase) {
    if (c == '"') quoted += '"';
    quoted += c;
  }
  quoted += "\"*";
  return quoted;
}

// Bump the version, and drop the old tables, when the layout changes.
constexpr int kLayout = 1;
// Stored instead of a size to have a file read again next time.
constexpr sqlite3_int64 kUnsettled = -1;

struct Entry {
  sqlite3_int64 row;
  sqlite3_int64 modified;
  sqlite3_int64 size;
};

void Migrate(sqlite3* database) {
  auto version = Prepare(database, "PRAGMA user_version");
  if (sqlite3_step(version.get()) != SQLITE_ROW)
    Fail(database, "Cannot read index version");
  const bool current = sqlite3_column_int(version.get(), 0) == kLayout;
  version.reset();
  if (current) return;
  Execute(database,
          "DROP TABLE IF EXISTS notes;"
          "DROP TABLE IF EXISTS bodies;"
          "DROP TABLE IF EXISTS files;"
          "CREATE TABLE files(row INTEGER PRIMARY KEY, id TEXT NOT NULL UNIQUE,"
          " modified INTEGER NOT NULL, size INTEGER NOT NULL);"
          "CREATE VIRTUAL TABLE bodies USING fts5("
          "id UNINDEXED, body, tokenize='unicode61 remove_diacritics 2');"
          "PRAGMA user_version = 1");
}

std::unordered_map<std::string, Entry> Indexed(sqlite3* database) {
  std::unordered_map<std::string, Entry> entries;
  auto query = Prepare(database, "SELECT row, id, modified, size FROM files");
  int result = SQLITE_OK;
  while ((result = sqlite3_step(query.get())) == SQLITE_ROW) {
    const auto* id =
        reinterpret_cast<const char*>(sqlite3_column_text(query.get(), 1));
    if (!id) throw std::runtime_error("Search index contains an invalid ID");
    entries.emplace(std::string(id, sqlite3_column_bytes(query.get(), 1)),
                    Entry{sqlite3_column_int64(query.get(), 0),
                          sqlite3_column_int64(query.get(), 2),
                          sqlite3_column_int64(query.get(), 3)});
  }
  if (result != SQLITE_DONE) Fail(database, "Cannot read search index");
  return entries;
}

}  // namespace

struct SearchIndex::Impl {
  explicit Impl(const std::filesystem::path& path) : database(sql::Open(path)) {
    // The apps and the MCP server may index the same notes at once.
    sqlite3_busy_timeout(database.get(), 5000);
    Transaction(database.get(), [this] {
      Migrate(database.get());
    });
  }

  sql::Database database;
};

SearchIndex::SearchIndex(const std::filesystem::path& database)
    : impl_(std::make_unique<Impl>(database)) {}

SearchIndex::~SearchIndex() = default;

std::vector<std::string> SearchIndex::Refresh(const MarkdownStore& store) {
  sqlite3* database = impl_->database.get();
  std::vector<std::string> ids;
  Transaction(database, [&] {
    auto indexed = Indexed(database);
    auto forget_body = Prepare(database, "DELETE FROM bodies WHERE rowid = ?");
    auto forget_file = Prepare(database, "DELETE FROM files WHERE row = ?");
    auto put_file = Prepare(database,
                            "INSERT INTO files(id, modified, size) "
                            "VALUES(?, ?, ?) ON CONFLICT(id) DO UPDATE SET "
                            "modified = excluded.modified, "
                            "size = excluded.size RETURNING row");
    auto put_body = Prepare(
        database, "INSERT INTO bodies(rowid, id, body) VALUES(?, ?, ?)");
    // A file written this recently may change again within its timestamp.
    const auto recent =
        std::filesystem::file_time_type::clock::now() - std::chrono::seconds(2);
    const auto stamps = store.Stamps();
    ids.reserve(stamps.size());
    for (const auto& stamp : stamps) {
      ids.push_back(stamp.id);
      const auto modified =
          static_cast<sqlite3_int64>(stamp.modified.time_since_epoch().count());
      const auto size = static_cast<sqlite3_int64>(stamp.size);
      const auto found = indexed.find(stamp.id);
      if (found != indexed.end()) {
        const Entry entry = found->second;
        indexed.erase(found);
        if (entry.modified == modified && entry.size == size) continue;
        Bind(database, forget_body.get(), 1, entry.row);
        Run(database, forget_body.get());
      }
      const auto contents = store.Read(stamp.id);
      if (!contents)
        throw std::runtime_error("Note disappeared during indexing: " +
                                 stamp.id);
      Bind(database, put_file.get(), 1, stamp.id);
      Bind(database, put_file.get(), 2, modified);
      Bind(database, put_file.get(), 3,
           stamp.modified < recent ? size : kUnsettled);
      if (sqlite3_step(put_file.get()) != SQLITE_ROW)
        Fail(database, "Cannot index note");
      const auto row = sqlite3_column_int64(put_file.get(), 0);
      Run(database, put_file.get());
      Bind(database, put_body.get(), 1, row);
      Bind(database, put_body.get(), 2, stamp.id);
      Bind(database, put_body.get(), 3, *contents);
      Run(database, put_body.get());
    }
    for (const auto& [id, entry] : indexed) {
      Bind(database, forget_body.get(), 1, entry.row);
      Run(database, forget_body.get());
      Bind(database, forget_file.get(), 1, entry.row);
      Run(database, forget_file.get());
    }
  });
  return ids;
}

std::vector<std::string> SearchIndex::Search(std::string_view phrase) const {
  if (phrase.empty()) return {};
  sqlite3* database = impl_->database.get();
  auto query = Prepare(
      database, "SELECT id FROM bodies WHERE bodies MATCH ? ORDER BY id");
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
