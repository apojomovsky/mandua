#include "mandua/search_index.h"

#include <sqlite3.h>

#include <algorithm>
#include <chrono>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

#include "mandua/markdown_store.h"
#include "mandua/text.h"
#include "mandua/wiki_links.h"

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
constexpr int kLayout = 9;
constexpr std::size_t kLineLimit = 200;

// The line starting before `at`, without cutting a UTF-8 sequence in half.
std::string_view LineAround(std::string_view contents, std::size_t at) {
  const auto newline = contents.rfind('\n', at);
  const auto start = newline == std::string_view::npos ? 0 : newline + 1;
  auto end = std::min(contents.find('\n', at), contents.size());
  end = std::min(end, start + kLineLimit);
  while (end < contents.size() && end > start &&
         (static_cast<unsigned char>(contents[end]) & 0xC0) == 0x80) {
    --end;
  }
  if (end > start && contents[end - 1] == '\r') --end;
  return contents.substr(start, end - start);
}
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
          "DROP TABLE IF EXISTS links;"
          "DROP TABLE IF EXISTS tasks;"
          "CREATE TABLE tasks(row INTEGER NOT NULL, line INTEGER NOT NULL,"
          " day TEXT NOT NULL, time TEXT NOT NULL, source TEXT NOT NULL,"
          " title TEXT NOT NULL, remind TEXT NOT NULL,"
          " steps INTEGER NOT NULL, steps_done INTEGER NOT NULL);"
          "CREATE INDEX tasks_row ON tasks(row);"
          "CREATE INDEX tasks_day ON tasks(day);"
          "CREATE TABLE links(row INTEGER NOT NULL, target TEXT NOT NULL,"
          " line INTEGER NOT NULL, text TEXT NOT NULL);"
          "CREATE INDEX links_row ON links(row);"
          "CREATE TABLE files(row INTEGER PRIMARY KEY, id TEXT NOT NULL UNIQUE,"
          " modified INTEGER NOT NULL, size INTEGER NOT NULL);"
          "CREATE VIRTUAL TABLE bodies USING fts5("
          "id UNINDEXED, body, tokenize='unicode61 remove_diacritics 2');"
          "PRAGMA user_version = 9");
  static_assert(kLayout == 9);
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

std::vector<NoteStamp> SearchIndex::Refresh(const MarkdownStore& store) {
  sqlite3* database = impl_->database.get();
  std::vector<NoteStamp> stamps;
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
    auto forget_links = Prepare(database, "DELETE FROM links WHERE row = ?");
    auto put_link = Prepare(database,
                            "INSERT INTO links(row, target, line, text) "
                            "VALUES(?, ?, ?, ?)");
    auto forget_tasks = Prepare(database, "DELETE FROM tasks WHERE row = ?");
    auto put_task = Prepare(database,
                            "INSERT INTO tasks(row, line, day, time, source, "
                            "title, remind, steps, steps_done) "
                            "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?)");
    // A file written this recently may change again within its timestamp.
    const auto recent =
        std::filesystem::file_time_type::clock::now() - std::chrono::seconds(2);
    stamps = store.Stamps();
    for (const auto& stamp : stamps) {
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
        Bind(database, forget_links.get(), 1, entry.row);
        Run(database, forget_links.get());
        Bind(database, forget_tasks.get(), 1, entry.row);
        Run(database, forget_tasks.get());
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
      for (const auto& link : FindWikiLinks(*contents)) {
        Bind(database, put_link.get(), 1, row);
        Bind(database, put_link.get(), 2, link.target);
        Bind(database, put_link.get(), 3,
             static_cast<sqlite3_int64>(link.line));
        Bind(database, put_link.get(), 4, LineAround(*contents, link.begin));
        Run(database, put_link.get());
      }
      const bool list = IsTaskList(stamp.id);
      for (const auto& task : TasksIn(*contents, /*dated=*/!list)) {
        if (task.done || (task.step && !task.due)) continue;
        Bind(database, put_task.get(), 1, row);
        Bind(database, put_task.get(), 2,
             static_cast<sqlite3_int64>(task.line));
        // Those of a list may have no date, which is empty here.
        const auto& due = task.due;
        Bind(database, put_task.get(), 3,
             due ? WriteDay(due->day) : std::string());
        Bind(database, put_task.get(), 4,
             due && due->time ? WriteTime(*due->time) : std::string());
        Bind(database, put_task.get(), 5, task.source);
        Bind(database, put_task.get(), 6, task.title);
        Bind(database, put_task.get(), 7,
             due && !due->reminds.empty() ? WriteReminds(due->reminds)
                                          : std::string());
        Bind(database, put_task.get(), 8,
             static_cast<sqlite3_int64>(task.steps));
        Bind(database, put_task.get(), 9,
             static_cast<sqlite3_int64>(task.steps_done));
        Run(database, put_task.get());
      }
    }
    for (const auto& [id, entry] : indexed) {
      Bind(database, forget_body.get(), 1, entry.row);
      Run(database, forget_body.get());
      Bind(database, forget_file.get(), 1, entry.row);
      Run(database, forget_file.get());
      Bind(database, forget_links.get(), 1, entry.row);
      Run(database, forget_links.get());
      Bind(database, forget_tasks.get(), 1, entry.row);
      Run(database, forget_tasks.get());
    }
  });
  return stamps;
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

std::vector<TextMatch> SearchIndex::Find(
    std::string_view query, std::size_t limit,
    const std::function<bool(const std::string&)>& skip) const {
  std::string all;
  for (std::size_t at = 0; at < query.size();) {
    const auto end = std::min(query.find(' ', at), query.size());
    const auto word = query.substr(at, end - at);
    at = end + 1;
    // Punctuation alone is not indexed, and nothing would match.
    if (CountWords(word) > 0) all += LiteralPhrase(word) + " ";
  }
  if (all.empty()) return {};
  sqlite3* database = impl_->database.get();
  auto found =
      Prepare(database,
              "SELECT id, body FROM bodies WHERE bodies MATCH ? ORDER BY rank");
  Bind(database, found.get(), 1, all);
  std::vector<TextMatch> matches;
  while (matches.size() < limit && sql::Step(database, found.get())) {
    auto id = sql::Column(found.get(), 0);
    if (skip && skip(id)) continue;
    matches.push_back({std::move(id), sql::Column(found.get(), 1)});
  }
  return matches;
}

void SearchIndex::Read(
    const std::vector<std::string>& ids,
    const std::function<void(std::size_t, const std::string&)>& use) const {
  sqlite3* database = impl_->database.get();
  for (std::size_t i = 0; i < ids.size(); ++i) {
    auto body = Prepare(database,
                        "SELECT body FROM bodies WHERE rowid = "
                        "(SELECT row FROM files WHERE id = ?)");
    Bind(database, body.get(), 1, ids[i]);
    if (sql::Step(database, body.get())) use(i, sql::Column(body.get(), 0));
  }
}

std::vector<IndexedLink> SearchIndex::Links() const {
  sqlite3* database = impl_->database.get();
  auto query = Prepare(database,
                       "SELECT files.id, links.target, links.line, links.text "
                       "FROM links JOIN files ON files.row = links.row "
                       "ORDER BY files.id, links.rowid");
  const auto column = [&query](int index) {
    const auto* text =
        reinterpret_cast<const char*>(sqlite3_column_text(query.get(), index));
    return text ? std::string(text, sqlite3_column_bytes(query.get(), index))
                : std::string();
  };
  std::vector<IndexedLink> links;
  int result = SQLITE_OK;
  while ((result = sqlite3_step(query.get())) == SQLITE_ROW) {
    links.push_back(
        {column(0), column(1),
         static_cast<std::size_t>(sqlite3_column_int64(query.get(), 2)),
         column(3)});
  }
  if (result != SQLITE_DONE) Fail(database, "Cannot read links");
  return links;
}

std::vector<DueTask> SearchIndex::Tasks(std::optional<Day> last) const {
  sqlite3* database = impl_->database.get();
  auto query = Prepare(database,
                       "SELECT files.id, tasks.day, tasks.time, tasks.source, "
                       "tasks.title, tasks.line, tasks.remind, tasks.steps, "
                       "tasks.steps_done FROM tasks "
                       "JOIN files ON files.row = tasks.row "
                       "WHERE ?1 = '' OR (day <> '' AND day <= ?1)");
  Bind(database, query.get(), 1, last ? WriteDay(*last) : std::string());
  std::vector<DueTask> tasks;
  while (sql::Step(database, query.get())) {
    const auto day = ReadDay(sql::Column(query.get(), 1));
    DueTask one;
    one.id = sql::Column(query.get(), 0);
    if (day) {
      one.task.due = Due{*day, ReadTime(sql::Column(query.get(), 2)),
                         ReadReminds(sql::Column(query.get(), 6))};
    }
    one.task.source = sql::Column(query.get(), 3);
    one.task.title = sql::Column(query.get(), 4);
    one.task.line =
        static_cast<std::size_t>(sqlite3_column_int64(query.get(), 5));
    one.task.steps =
        static_cast<std::size_t>(sqlite3_column_int64(query.get(), 7));
    one.task.steps_done =
        static_cast<std::size_t>(sqlite3_column_int64(query.get(), 8));
    tasks.push_back(std::move(one));
  }
  return tasks;
}

}  // namespace mandua
