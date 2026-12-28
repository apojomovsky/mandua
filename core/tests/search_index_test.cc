#include "mandua/search_index.h"

#include <sqlite3.h>

#include <chrono>
#include <fstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/markdown_store.h"

#include "test_directory.h"

TEST_CASE("search indexes note content as literal Unicode-aware phrases") {
  TemporaryDirectory temporary;
  mandua::MarkdownStore store(temporary.Path() / "notes");
  store.Save("zebra", "# Coffee\nA good cup of coffee.");
  store.Save("apple", "# Café\nA good cup of tea.");
  mandua::SearchIndex index(temporary.Path() / "cache" / "index.sqlite");
  index.Refresh(store);
  REQUIRE(index.Search("GOOD CUP") ==
          std::vector<std::string>{"apple", "zebra"});
  REQUIRE(index.Search("cafe") == std::vector<std::string>{"apple"});
  REQUIRE(index.Search("coffee") == std::vector<std::string>{"zebra"});
  REQUIRE(index.Search("").empty());
  REQUIRE(index.Search("coffee OR tea").empty());
  REQUIRE(index.Search("coffee \" OR tea").empty());
}

TEST_CASE("refresh tracks external edits and deletion") {
  TemporaryDirectory temporary;
  mandua::MarkdownStore store(temporary.Path() / "notes");
  mandua::SearchIndex index(temporary.Path() / "index.sqlite");
  store.Save("first", "old content");
  index.Refresh(store);
  REQUIRE(index.Search("old") == std::vector<std::string>{"first"});
  std::ofstream(temporary.Path() / "notes" / "first.md") << "new content";
  std::ofstream(temporary.Path() / "notes" / "second.md") << "new content";
  index.Refresh(store);
  REQUIRE(index.Search("old").empty());
  REQUIRE(index.Search("new") == std::vector<std::string>{"first", "second"});
  REQUIRE(store.Remove("first"));
  index.Refresh(store);
  REQUIRE(index.Search("new") == std::vector<std::string>{"second"});
}

TEST_CASE("a failed refresh preserves the previous committed index") {
  TemporaryDirectory temporary;
  const auto notes = temporary.Path() / "notes";
  mandua::MarkdownStore store(notes);
  mandua::SearchIndex index(temporary.Path() / "index.sqlite");
  store.Save("first", "preserved content");
  index.Refresh(store);
  std::filesystem::remove_all(notes);
  REQUIRE_THROWS(index.Refresh(store));
  REQUIRE(index.Search("preserved") == std::vector<std::string>{"first"});
}

TEST_CASE("refresh reads only the notes that changed") {
  TemporaryDirectory temporary;
  const auto notes = temporary.Path() / "notes";
  mandua::MarkdownStore store(notes);
  mandua::SearchIndex index(temporary.Path() / "index.sqlite");
  store.Save("settled", "quiet words");
  std::filesystem::last_write_time(
      notes / "settled.md",
      std::filesystem::file_time_type::clock::now() - std::chrono::hours(1));
  index.Refresh(store);
  // An unreadable file proves that it is not opened again.
  std::filesystem::permissions(notes / "settled.md",
                               std::filesystem::perms::none);
  store.Save("other", "more");
  const auto stamps = index.Refresh(store);
  REQUIRE(stamps.size() == 2);
  REQUIRE(stamps[0].id == "other");
  REQUIRE(stamps[1].id == "settled");
  REQUIRE(index.Search("quiet") == std::vector<std::string>{"settled"});
}

TEST_CASE("an immediate edit of the same size is noticed") {
  TemporaryDirectory temporary;
  mandua::MarkdownStore store(temporary.Path() / "notes");
  mandua::SearchIndex index(temporary.Path() / "index.sqlite");
  store.Save("first", "aaaa");
  index.Refresh(store);
  const auto path = temporary.Path() / "notes" / "first.md";
  const auto written = std::filesystem::last_write_time(path);
  std::ofstream(path) << "bbbb";
  std::filesystem::last_write_time(path, written);
  index.Refresh(store);
  REQUIRE(index.Search("bbbb") == std::vector<std::string>{"first"});
  REQUIRE(index.Search("aaaa").empty());
}

TEST_CASE("an index in the previous layout is rebuilt") {
  TemporaryDirectory temporary;
  const auto database = temporary.Path() / "index.sqlite";
  sqlite3* old = nullptr;
  REQUIRE(sqlite3_open(database.string().c_str(), &old) == SQLITE_OK);
  REQUIRE(sqlite3_exec(old,
                       "CREATE VIRTUAL TABLE notes USING fts5(id, body);"
                       "INSERT INTO notes VALUES('gone', 'stale')",
                       nullptr, nullptr, nullptr) == SQLITE_OK);
  REQUIRE(sqlite3_close(old) == SQLITE_OK);
  mandua::MarkdownStore store(temporary.Path() / "notes");
  store.Save("first", "fresh");
  mandua::SearchIndex index(database);
  REQUIRE(index.Search("stale").empty());
  index.Refresh(store);
  REQUIRE(index.Search("fresh") == std::vector<std::string>{"first"});
}

TEST_CASE("a corrupt cache is reported without replacing it") {
  TemporaryDirectory temporary;
  const auto database = temporary.Path() / "index.sqlite";
  std::ofstream(database) << "not a database";
  REQUIRE_THROWS(mandua::SearchIndex(database));
  std::ifstream input(database);
  std::string content;
  std::getline(input, content);
  REQUIRE(content == "not a database");
}
