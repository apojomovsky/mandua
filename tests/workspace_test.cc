#include "mandua/workspace.h"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "test_directory.h"

namespace {

std::vector<std::string> Ids(const std::vector<mandua::NoteSummary>& notes) {
  std::vector<std::string> ids;
  for (const auto& note : notes) ids.push_back(note.id);
  return ids;
}

}  // namespace

TEST_CASE("notes are created from names and never overwritten") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  REQUIRE(workspace.Create("  Shopping List! ") == "shopping-list");
  REQUIRE(workspace.Read("shopping-list") == "# Shopping List!\n\n");
  REQUIRE_THROWS_AS(workspace.Create("shopping list"), std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.Create(" ?! "), std::invalid_argument);
  REQUIRE(workspace.Notes().at(0).title == "Shopping List!");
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
}

TEST_CASE("queries match identifiers and word prefixes in text") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  workspace.Create("groceries");
  workspace.Create("work");
  workspace.Save("work", "# work\n\n", "Quarterly planning");
  REQUIRE(Ids(workspace.Notes("GROC")) ==
          std::vector<std::string>{"groceries"});
  REQUIRE(Ids(workspace.Notes("quarterly plan")) ==
          std::vector<std::string>{"work"});
  REQUIRE(workspace.Notes("!!! \"").empty());
  REQUIRE(workspace.Notes().size() == 2);
}
