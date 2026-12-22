#include "mandua/markdown_store.h"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "test_directory.h"

namespace fs = std::filesystem;
using mandua::MarkdownStore;

TEST_CASE("notes persist exact Markdown and can be replaced") {
  TemporaryDirectory temporary;
  const auto root = temporary.Path() / "notes";
  MarkdownStore store(root);
  REQUIRE(fs::is_directory(root));
  REQUIRE_FALSE(store.Read("one").has_value());
  store.Save("one", "# Hello\n\nMandua\n");
  REQUIRE(store.Read("one") == "# Hello\n\nMandua\n");
  store.Save("one", "");
  REQUIRE(store.Read("one").has_value());
  REQUIRE(*store.Read("one") == "");
  REQUIRE(MarkdownStore(root).Read("one") == "");
}

TEST_CASE("invalid identifiers are rejected by every operation") {
  TemporaryDirectory temporary;
  MarkdownStore store(temporary.Path());
  for (const std::string id :
       {"", ".", "..", "../escape", "a/b", "a\\b", "some note", "note.md"}) {
    CAPTURE(id);
    REQUIRE_THROWS_AS(store.Read(id), std::invalid_argument);
    REQUIRE_THROWS_AS(store.Save(id, "x"), std::invalid_argument);
    REQUIRE_THROWS_AS(store.Remove(id), std::invalid_argument);
  }
}

TEST_CASE("external edits and deletions are visible") {
  TemporaryDirectory temporary;
  MarkdownStore store(temporary.Path());
  store.Save("z", "z");
  std::ofstream(temporary.Path() / "a.md") << "external";
  std::ofstream(temporary.Path() / "ignored.txt") << "ignore";
  std::ofstream(temporary.Path() / "invalid name.md") << "ignore";
  fs::create_directory(temporary.Path() / "directory.md");
  REQUIRE(store.List() == std::vector<std::string>{"a", "z"});
  REQUIRE(store.Read("a") == "external");
  REQUIRE(store.Remove("a"));
  REQUIRE_FALSE(store.Remove("a"));
  REQUIRE_FALSE(store.Read("a").has_value());
}

TEST_CASE("filesystem errors are surfaced") {
  TemporaryDirectory temporary;
  const auto file = temporary.Path() / "file";
  std::ofstream(file) << "not a directory";
  REQUIRE_THROWS(MarkdownStore(file));
  MarkdownStore store(temporary.Path());
  fs::create_directory(temporary.Path() / "directory.md");
  REQUIRE_THROWS(store.Read("directory"));
  REQUIRE_THROWS(store.Remove("directory"));
  REQUIRE_THROWS(store.Save("directory", "must not overwrite a directory"));
  REQUIRE(fs::is_directory(temporary.Path() / "directory.md"));
}
