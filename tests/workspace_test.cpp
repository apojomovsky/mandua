#include "mandua/workspace.h"

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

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
  mandua::Workspace workspace(temporary.path());
  REQUIRE(workspace.create("  Shopping List! ") == "shopping-list");
  REQUIRE(workspace.read("shopping-list") == "# Shopping List!\n\n");
  REQUIRE_THROWS_AS(workspace.create("shopping list"), std::invalid_argument);
  REQUIRE_THROWS_AS(workspace.create(" ?! "), std::invalid_argument);
  REQUIRE(workspace.notes().at(0).title == "Shopping List!");
}

TEST_CASE("saving preserves changes made elsewhere as a conflict copy") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.path());
  const auto id = workspace.create("a");
  const auto original = *workspace.read(id);
  std::ofstream(temporary.path() / "a.md") << "external";
  const auto first = workspace.save(id, original, "mine");
  REQUIRE(first.conflict);
  REQUIRE(first.id == "a-conflict");
  REQUIRE(workspace.read(id) == "external");
  REQUIRE(workspace.read(first.id) == "mine");
  REQUIRE(workspace.save(id, original, "other").id == "a-conflict-2");
  const auto clean = workspace.save(id, "external", "updated");
  REQUIRE_FALSE(clean.conflict);
  REQUIRE(workspace.read(id) == "updated");
}

TEST_CASE("trashing never overwrites earlier trashed notes") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.path());
  for (int i = 0; i < 2; ++i) {
    workspace.create("a");
    REQUIRE(workspace.trash("a"));
  }
  REQUIRE_FALSE(workspace.trash("a"));
  REQUIRE(workspace.notes().empty());
  REQUIRE(std::filesystem::exists(temporary.path() / ".trash" / "a.md"));
  REQUIRE(std::filesystem::exists(temporary.path() / ".trash" / "a-2.md"));
}

TEST_CASE("queries match identifiers and word prefixes in text") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.path());
  workspace.create("groceries");
  workspace.create("work");
  workspace.save("work", "# work\n\n", "Quarterly planning");
  REQUIRE(Ids(workspace.notes("GROC")) ==
          std::vector<std::string>{"groceries"});
  REQUIRE(Ids(workspace.notes("quarterly plan")) ==
          std::vector<std::string>{"work"});
  REQUIRE(workspace.notes("!!! \"").empty());
  REQUIRE(workspace.notes().size() == 2);
}
