#include "mandua/note_tree.h"

#include <set>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "test_directory.h"

namespace {

std::vector<std::string> Draw(const std::vector<mandua::TreeRow>& rows) {
  std::vector<std::string> lines;
  for (const auto& row : rows) {
    lines.push_back(std::string(static_cast<std::size_t>(row.depth), ' ') +
                    row.name + (row.folder ? "/" : ""));
  }
  return lines;
}

}  // namespace

TEST_CASE("the tree nests folders and hides collapsed contents") {
  const std::vector<std::string> ids{"a/b/c", "a/d", "e/f", "g"};
  REQUIRE(Draw(mandua::BuildTree(ids)) ==
          std::vector<std::string>{"a/", " b/", "  c", " d", "e/", " f", "g"});
  REQUIRE(Draw(mandua::BuildTree(ids, {"a"})) ==
          std::vector<std::string>{"a/", "e/", " f", "g"});
  REQUIRE(Draw(mandua::BuildTree(ids, {"a/b"})) ==
          std::vector<std::string>{"a/", " b/", " d", "e/", " f", "g"});
}

TEST_CASE("the tree shows empty folders") {
  REQUIRE(Draw(mandua::BuildTree({"a/b/", "a/c", "d/", "e"})) ==
          std::vector<std::string>{"a/", " b/", " c", "d/", "e"});
  REQUIRE(Draw(mandua::BuildTree({"a/b/", "d/"}, {"a"})) ==
          std::vector<std::string>{"a/", "d/"});
}

TEST_CASE("folded folders are unfolded around a path and follow moves") {
  std::set<std::string> collapsed{"a", "a/b", "ab", "c"};
  mandua::MoveCollapsed(collapsed, "a", "x/y");
  REQUIRE(collapsed == std::set<std::string>{"x/y", "x/y/b", "ab", "c"});
  mandua::RevealPath(collapsed, "x/y/b/note");
  REQUIRE(collapsed == std::set<std::string>{"ab", "c"});
  mandua::RevealPath(collapsed, "c");
  REQUIRE(collapsed == std::set<std::string>{"ab", "c"});
}

TEST_CASE("folded folders are remembered") {
  TemporaryDirectory temporary;
  CHECK(mandua::FoldedFolders(temporary.Path()).empty());
  const std::set<std::string> folded = {"a", "a/b c", "\xc3\xb1"};
  mandua::KeepFoldedFolders(temporary.Path(), folded);
  CHECK(mandua::FoldedFolders(temporary.Path()) == folded);
  mandua::KeepFoldedFolders(temporary.Path(), {});
  CHECK(mandua::FoldedFolders(temporary.Path()).empty());
  CHECK(mandua::AllFolders({"a/b/c", "a/d", "e", "f/"}) ==
        std::set<std::string>{"a", "a/b", "f"});
}
