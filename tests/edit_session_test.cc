#include "mandua/edit_session.h"

#include <filesystem>
#include <fstream>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "test_directory.h"

TEST_CASE("a session saves only edits and follows conflict copies") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  mandua::EditSession session(workspace);
  REQUIRE(session.Open("a"));
  REQUIRE_FALSE(session.Save("# a\n\n").has_value());

  std::ofstream(temporary.Path() / "a.md") << "external";
  const auto result = session.Save("mine");
  REQUIRE(result->conflict);
  REQUIRE(session.Id() == "a-conflict");
  REQUIRE_FALSE(session.Save("mine").has_value());
  REQUIRE_FALSE(session.Save("more")->conflict);
  REQUIRE(workspace.Read("a") == "external");
}

TEST_CASE("a renamed note stays open and saves to its new name") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  mandua::EditSession session(workspace);
  REQUIRE(session.Open("a"));
  REQUIRE(session.Rename("b") == "b");
  REQUIRE_FALSE(session.Save("mine")->conflict);
  REQUIRE(workspace.Read("b") == "mine");
  REQUIRE_FALSE(workspace.Read("a"));
}

TEST_CASE("refreshing picks up external edits and deletion") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  mandua::EditSession session(workspace);
  REQUIRE_FALSE(session.Open("missing"));
  REQUIRE(session.Open(std::string("a")));
  REQUIRE_FALSE(session.Refresh());
  std::ofstream(temporary.Path() / "a.md") << "external";
  REQUIRE(session.Refresh());
  REQUIRE(session.Contents() == "external");
  std::filesystem::remove(temporary.Path() / "a.md");
  REQUIRE(session.Refresh());
  REQUIRE(session.Id().empty());
}

TEST_CASE("content that is not text is never rewritten") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  for (const auto& bytes :
       {std::string("bad\xff"), std::string("nul\0byte", 8)}) {
    std::ofstream(temporary.Path() / "b.md", std::ios::binary) << bytes;
    mandua::EditSession session(workspace);
    REQUIRE(session.Open("b"));
    REQUIRE(session.ReadOnly());
    REQUIRE_FALSE(session.Save("edited").has_value());
    REQUIRE(workspace.Read("b") == bytes);
  }
}

TEST_CASE("a session follows its note when the folder moves") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a/x");
  mandua::EditSession session(workspace);
  REQUIRE(session.Open("a/x"));
  workspace.RenameFolder("a", "b");
  REQUIRE_FALSE(session.Follow("b/x"));
  REQUIRE(session.Id() == "b/x");
  REQUIRE_FALSE(session.Save("mine")->conflict);
  REQUIRE(workspace.Read("b/x") == "mine");
}
