#include "mandua/search_index.h"

#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <string>
#include <vector>

#include "mandua/markdown_store.h"
#include "test_directory.h"

TEST_CASE("search indexes note content as literal Unicode-aware phrases") {
  TemporaryDirectory temporary;
  mandua::MarkdownStore store(temporary.path() / "notes");
  store.save("zebra", "# Coffee\nA good cup of coffee.");
  store.save("apple", "# Café\nA good cup of tea.");
  mandua::SearchIndex index(temporary.path() / "cache" / "index.sqlite");
  index.refresh(store);
  REQUIRE(index.search("GOOD CUP") ==
          std::vector<std::string>{"apple", "zebra"});
  REQUIRE(index.search("cafe") == std::vector<std::string>{"apple"});
  REQUIRE(index.search("coffee") == std::vector<std::string>{"zebra"});
  REQUIRE(index.search("").empty());
  REQUIRE(index.search("coffee OR tea").empty());
  REQUIRE(index.search("coffee \" OR tea").empty());
}

TEST_CASE("refresh tracks external edits and deletion") {
  TemporaryDirectory temporary;
  mandua::MarkdownStore store(temporary.path() / "notes");
  mandua::SearchIndex index(temporary.path() / "index.sqlite");
  store.save("first", "old content");
  index.refresh(store);
  REQUIRE(index.search("old") == std::vector<std::string>{"first"});
  std::ofstream(temporary.path() / "notes" / "first.md") << "new content";
  std::ofstream(temporary.path() / "notes" / "second.md") << "new content";
  index.refresh(store);
  REQUIRE(index.search("old").empty());
  REQUIRE(index.search("new") == std::vector<std::string>{"first", "second"});
  REQUIRE(store.remove("first"));
  index.refresh(store);
  REQUIRE(index.search("new") == std::vector<std::string>{"second"});
}

TEST_CASE("a failed refresh preserves the previous committed index") {
  TemporaryDirectory temporary;
  const auto notes = temporary.path() / "notes";
  mandua::MarkdownStore store(notes);
  mandua::SearchIndex index(temporary.path() / "index.sqlite");
  store.save("first", "preserved content");
  index.refresh(store);
  std::filesystem::remove_all(notes);
  REQUIRE_THROWS(index.refresh(store));
  REQUIRE(index.search("preserved") == std::vector<std::string>{"first"});
}

TEST_CASE("a corrupt cache is reported without replacing it") {
  TemporaryDirectory temporary;
  const auto database = temporary.path() / "index.sqlite";
  std::ofstream(database) << "not a database";
  REQUIRE_THROWS(mandua::SearchIndex(database));
  std::ifstream input(database);
  std::string content;
  std::getline(input, content);
  REQUIRE(content == "not a database");
}
