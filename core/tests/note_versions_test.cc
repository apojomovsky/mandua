#include "mandua/note_versions.h"

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/note_tree.h"
#include "mandua/workspace.h"

#include "test_directory.h"

namespace {

using Names = std::vector<std::string>;

TEST_CASE("versions of a note are those that share its name") {
  CHECK(mandua::SharedName("Plan") == "Plan");
  CHECK(mandua::SharedName("Plan-conflict") == "Plan");
  CHECK(mandua::SharedName("work/Plan-conflict-12") == "work/Plan");
  CHECK(mandua::SharedName("Plan-2") == "Plan-2");
  CHECK(mandua::SharedName("work/-conflict") == "work/-conflict");
  CHECK(mandua::SharedName("2026") == "2026");

  const Names ids = {"Alone-conflict",  "Plan",     "Plan-conflict",
                     "Plan-conflict-2", "Planning", "work/Plan"};
  using Counts = std::map<std::string, std::size_t>;
  CHECK(mandua::CountVersions(ids) ==
        Counts{{"Plan", 3}, {"Plan-conflict", 3}, {"Plan-conflict-2", 3}});
  CHECK(mandua::OtherVersions(ids, "Plan-conflict") ==
        Names{"Plan", "Plan-conflict-2"});
  CHECK(mandua::OtherVersions(ids, "Planning").empty());
  CHECK(mandua::OtherVersions(ids, "Alone-conflict").empty());

  const auto rows = mandua::BuildTree(ids);
  CHECK(rows[0].versions == 0);
  CHECK(rows[1].versions == 3);
}

TEST_CASE("keeping a version trashes the others and gives it the name") {
  const TemporaryDirectory at;
  mandua::Workspace workspace(at.Path());
  workspace.Create("Links");
  workspace.Save("Links", workspace.Read("Links").value(), "[[Plan]]");
  workspace.Create("Plan");
  const auto original = workspace.Read("Plan").value();
  workspace.Save("Plan", original, "theirs");
  REQUIRE(workspace.Save("Plan", original, "mine").id == "Plan-conflict");
  CHECK(workspace.OtherVersions("Plan") == Names{"Plan-conflict"});

  CHECK(workspace.KeepVersion("Plan-conflict") == "Plan");
  CHECK(workspace.Read("Plan") == "mine");
  CHECK_FALSE(workspace.Read("Plan-conflict"));
  CHECK(workspace.OtherVersions("Plan").empty());
  CHECK(workspace.Read("Links") == "[[Plan]]");
  // The other is a restore away.
  REQUIRE(workspace.InTrash().size() == 1);
  const auto back = workspace.RestoreLast();
  REQUIRE(back);
  CHECK(workspace.Read(back->path) == "theirs");
  CHECK_THROWS(workspace.KeepVersion("None"));
}

}  // namespace
