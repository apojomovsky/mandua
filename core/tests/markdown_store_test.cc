#include "mandua/markdown_store.h"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"

#include "test_directory.h"

namespace fs = std::filesystem;
using mandua::MarkdownStore;

TEST_CASE("a stamp has the time and the size of its file") {
  const TemporaryDirectory temporary;
  const mandua::MarkdownStore store(temporary.Path());
  store.Save("a", "text");
  store.Save("b/\u00e1", "longer text");
  const auto stamps = store.Stamps();
  REQUIRE(stamps.size() == 2);
  CHECK(stamps[1].id == "b/\u00e1");
  for (const auto& stamp : stamps) {
    const auto file = temporary.Path() / mandua::PathFromUtf8(stamp.id + ".md");
    // Times of Android cannot be written in a message, so only the answer is.
    const bool same_time =
        stamp.modified == std::filesystem::last_write_time(file);
    CHECK(same_time);
    CHECK(stamp.size == std::filesystem::file_size(file));
  }
}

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
       {"", ".", "..", "../escape", "a/../b", "/abs", "a/", "a//b", ".hidden",
        "a/.hidden", "a\\b", "a\nb", "a\x7f", "c1\xc2\x9b", "bad\xff",
        "overlong\xc0\xaf", "surrogate\xed\xa0\x80"}) {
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
  std::ofstream(temporary.Path() / ".hidden.md") << "ignore";
  fs::create_directory(temporary.Path() / ".trash");
  std::ofstream(temporary.Path() / ".trash" / "old.md") << "ignore";
  fs::create_directory(temporary.Path() / "directory.md");
  REQUIRE(store.List() == std::vector<std::string>{"a", "z"});
  REQUIRE(store.Read("a") == "external");
  REQUIRE(store.Remove("a"));
  REQUIRE_FALSE(store.Remove("a"));
  REQUIRE_FALSE(store.Read("a").has_value());
}

TEST_CASE("folders and ordinary filenames are notes") {
  TemporaryDirectory temporary;
  MarkdownStore store(temporary.Path());
  store.Save("projects/Road map", "plan");
  store.Save("Café ñandutí (v2.1)", "tea");
  REQUIRE(fs::is_regular_file(temporary.Path() / "projects" / "Road map.md"));
  REQUIRE(store.List() ==
          std::vector<std::string>{"Café ñandutí (v2.1)", "projects/Road map"});
  REQUIRE(store.Read("projects/Road map") == "plan");
  REQUIRE_FALSE(store.Read("missing/note").has_value());
  REQUIRE(store.Remove("projects/Road map"));
}

TEST_CASE("symbolic links never lead reads or writes outside the store") {
  TemporaryDirectory temporary;
  const auto outside = temporary.Path() / "outside";
  fs::create_directory(outside);
  std::ofstream(outside / "secret.md") << "secret";
  MarkdownStore store(temporary.Path() / "notes");
  fs::create_directory_symlink(outside, temporary.Path() / "notes" / "link");
  fs::create_symlink(outside / "secret.md",
                     temporary.Path() / "notes" / "alias.md");
  REQUIRE(store.List().empty());
  REQUIRE_THROWS(store.Read("alias"));
  REQUIRE_THROWS(store.Read("link/secret"));
  REQUIRE_THROWS(store.Save("link/new", "x"));
  REQUIRE_THROWS(store.Remove("link/secret"));
  REQUIRE_FALSE(fs::exists(outside / "new.md"));
  REQUIRE(fs::exists(outside / "secret.md"));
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

TEST_CASE("names that Windows takes for something else are known") {
  for (const char* name : {"Meeting: Monday.md",
                           "C:/x.md",
                           "C:x",
                           "note.md:stream",
                           "CON",
                           "con.md",
                           "a/NUL .txt",
                           "COM1",
                           "lpt9.md",
                           "COM\u00b2",
                           "a./b",
                           "end ",
                           "end.",
                           "what?.md",
                           "a|b",
                           "\"a\"",
                           "<a>",
                           "a*",
                           "CONOUT$",
                           "MANDUA~1/x.md",
                           "NOTES~12.md"}) {
    INFO(name);
    CHECK_FALSE(mandua::AllowedOnWindows(name));
  }
  for (const char* name :
       {"note.md", "a b/c.d.md", "CONSOLE.md", "COM.md", "COM10.md",
        "ma\u00f1ana.md", "icon", "~", "a~b.md", "version~1 final.md"}) {
    INFO(name);
    CHECK(mandua::AllowedOnWindows(name));
  }
}
