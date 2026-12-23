#include "mandua/note_tree.h"

#include <set>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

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

TEST_CASE("fuzzy matching prefers filenames and word starts") {
  const std::vector<std::string> ids{"meetings/random", "projects/Road map",
                                     "broadcast mop"};
  REQUIRE(mandua::FuzzyFilter(ids, "").size() == 3);
  REQUIRE(mandua::FuzzyFilter(ids, "rm").front() == "projects/Road map");
  REQUIRE(mandua::FuzzyFilter(ids, "ROAD MAP").front() == "projects/Road map");
  REQUIRE(mandua::FuzzyFilter(ids, "zzz").empty());
}

TEST_CASE("An exact word outranks letters scattered over other entries") {
  const std::vector<std::string> titles = {"Split Right", "Toggle Light Theme"};
  REQUIRE(mandua::FuzzyFilter(titles, "light").front() == "Toggle Light Theme");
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
