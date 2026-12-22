#include "mandua/markdown_store.h"

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
using mandua::MarkdownStore;

namespace {

class TemporaryDirectory {
 public:
  TemporaryDirectory()
      : path_(fs::temp_directory_path() /
              ("mandua-test-" + std::to_string(std::chrono::steady_clock::now()
                                                   .time_since_epoch()
                                                   .count()))) {
    fs::create_directory(path_);
  }
  ~TemporaryDirectory() { fs::remove_all(path_); }
  const fs::path& path() const { return path_; }

 private:
  fs::path path_;
};

}  // namespace

TEST_CASE("notes persist exact Markdown and can be replaced") {
  TemporaryDirectory temporary;
  const auto root = temporary.path() / "notes";
  MarkdownStore store(root);
  REQUIRE(fs::is_directory(root));
  REQUIRE_FALSE(store.read("one").has_value());
  store.save("one", "# Hello\n\nMandua\n");
  REQUIRE(store.read("one") == "# Hello\n\nMandua\n");
  store.save("one", "");
  REQUIRE(store.read("one").has_value());
  REQUIRE(*store.read("one") == "");
  REQUIRE(MarkdownStore(root).read("one") == "");
}

TEST_CASE("invalid identifiers are rejected by every operation") {
  TemporaryDirectory temporary;
  MarkdownStore store(temporary.path());
  for (const std::string id :
       {"", ".", "..", "../escape", "a/b", "a\\b", "some note", "note.md"}) {
    CAPTURE(id);
    REQUIRE_THROWS_AS(store.read(id), std::invalid_argument);
    REQUIRE_THROWS_AS(store.save(id, "x"), std::invalid_argument);
    REQUIRE_THROWS_AS(store.remove(id), std::invalid_argument);
  }
}

TEST_CASE("external edits and deletions are visible") {
  TemporaryDirectory temporary;
  MarkdownStore store(temporary.path());
  store.save("z", "z");
  std::ofstream(temporary.path() / "a.md") << "external";
  std::ofstream(temporary.path() / "ignored.txt") << "ignore";
  std::ofstream(temporary.path() / "invalid name.md") << "ignore";
  fs::create_directory(temporary.path() / "directory.md");
  REQUIRE(store.list() == std::vector<std::string>{"a", "z"});
  REQUIRE(store.read("a") == "external");
  REQUIRE(store.remove("a"));
  REQUIRE_FALSE(store.remove("a"));
  REQUIRE_FALSE(store.read("a").has_value());
}

TEST_CASE("filesystem errors are surfaced") {
  TemporaryDirectory temporary;
  const auto file = temporary.path() / "file";
  std::ofstream(file) << "not a directory";
  REQUIRE_THROWS(MarkdownStore(file));
  MarkdownStore store(temporary.path());
  fs::create_directory(temporary.path() / "directory.md");
  REQUIRE_THROWS(store.read("directory"));
  REQUIRE_THROWS(store.remove("directory"));
  REQUIRE_THROWS(store.save("directory", "must not overwrite a directory"));
  REQUIRE(fs::is_directory(temporary.path() / "directory.md"));
}
