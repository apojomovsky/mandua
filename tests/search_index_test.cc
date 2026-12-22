#include "mandua/search_index.h"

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
