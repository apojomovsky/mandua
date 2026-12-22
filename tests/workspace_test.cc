#include "mandua/workspace.h"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "test_directory.h"

TEST_CASE("every change made through the workspace is announced") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  int changes = 0;
  workspace.OnChange([&] {
    ++changes;
  });
  workspace.Create("a");
  workspace.Save("a", "# a\n\n", "text");
  workspace.Rename("a", "b");
  workspace.Trash("b");
  REQUIRE(changes == 4);
  REQUIRE_FALSE(workspace.Read("b"));
  REQUIRE_FALSE(workspace.Trash("b"));
  REQUIRE(changes == 4);
}

TEST_CASE("notes are created from names and never overwritten") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  REQUIRE(workspace.Create("  Lists / Shopping List! ") ==
          "Lists/Shopping List!");
  REQUIRE(workspace.Read("Lists/Shopping List!") == "# Shopping List!\n\n");
  REQUIRE_THROWS_AS(workspace.Create("Lists/Shopping List!"),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.Create("  "), std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.Create("Lists/ "), std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.Create("../x"), std::invalid_argument);
}

TEST_CASE("folders are listed before notes at every level") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  for (const auto* name : {"a", "b/z", "b/c/d", "b-side", "c/e"}) {
    workspace.Create(name);
  }
  REQUIRE(workspace.Notes() ==
          std::vector<std::string>{"b/c/d", "b/z", "c/e", "a", "b-side"});
}

TEST_CASE("saving preserves changes made elsewhere as a conflict copy") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  const auto id = workspace.Create("a");
  const auto original = *workspace.Read(id);
  std::ofstream(temporary.Path() / "a.md") << "external";
  const auto first = workspace.Save(id, original, "mine");
  REQUIRE(first.conflict);
  REQUIRE(first.id == "a-conflict");
  REQUIRE(workspace.Read(id) == "external");
  REQUIRE(workspace.Read(first.id) == "mine");
  REQUIRE(workspace.Save(id, original, "other").id == "a-conflict-2");
  const auto clean = workspace.Save(id, "external", "updated");
  REQUIRE_FALSE(clean.conflict);
  REQUIRE(workspace.Read(id) == "updated");
}

TEST_CASE("renaming moves a note without replacing another") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("a");
  workspace.Create("b");
  REQUIRE(workspace.Rename("a", " work / Plan ") == "work/Plan");
  REQUIRE(workspace.Read("work/Plan") == "# a\n\n");
  REQUIRE_FALSE(workspace.Read("a"));
  REQUIRE(workspace.Rename("work/Plan", "work/Plan") == "work/Plan");
  REQUIRE_THROWS_AS(workspace.Rename("b", "work/Plan"), std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.Rename("b", "../x"), std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.Rename("a", "c"), std::invalid_argument);
  REQUIRE(workspace.Read("b") == "# b\n\n");
}

TEST_CASE("trashing never overwrites earlier trashed notes") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  for (int i = 0; i < 2; ++i) {
    workspace.Create("a");
    REQUIRE(workspace.Trash("a"));
  }
  REQUIRE_FALSE(workspace.Trash("a"));
  REQUIRE(workspace.Notes().empty());
  REQUIRE(std::filesystem::exists(temporary.Path() / ".trash" / "a.md"));
  REQUIRE(std::filesystem::exists(temporary.Path() / ".trash" / "a-2.md"));
  workspace.Create("folder/a");
  REQUIRE(workspace.Trash("folder/a"));
  REQUIRE(
      std::filesystem::exists(temporary.Path() / ".trash" / "folder" / "a.md"));
}

TEST_CASE("queries match identifiers and word prefixes in text") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("groceries");
  workspace.Create("work");
  workspace.Save("work", "# work\n\n", "Quarterly planning");
  REQUIRE(workspace.Notes("GROC") == std::vector<std::string>{"groceries"});
  REQUIRE(workspace.Notes("quarterly plan") ==
          std::vector<std::string>{"work"});
  REQUIRE(workspace.Notes("!!! \"").empty());
  REQUIRE(workspace.Notes().size() == 2);
}
