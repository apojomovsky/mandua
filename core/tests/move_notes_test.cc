#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/workspace.h"

#include "test_directory.h"

namespace {

using Ids = std::vector<std::string>;

void Write(const TemporaryDirectory& directory, const std::string& id,
           const std::string& text) {
  const auto file = directory.Path() / (id + ".md");
  std::filesystem::create_directories(file.parent_path());
  std::ofstream(file) << text;
}

}  // namespace

TEST_CASE("several notes move to a folder with their links, and back") {
  const TemporaryDirectory directory;
  Write(directory, "One", "to [[Two]]\n");
  Write(directory, "a/Two", "to [[One]]\n");
  Write(directory, "b/Three", "three\n");
  Write(directory, "Other", "[[a/Two]] and [[b/Three]]\n");
  mandua::Workspace workspace(directory.Path());

  const auto move = workspace.MoveNotes({"One", "a/Two", "b/Three"}, "b/new");
  CHECK(move.path == "b/new");
  CHECK(move.notes.size() == 3);
  CHECK(workspace.Notes() ==
        Ids{"b/new/One", "b/new/Three", "b/new/Two", "Other"});
  CHECK(workspace.Read("Other") == "[[b/new/Two]] and [[b/new/Three]]\n");
  CHECK(workspace.Backlinks("b/new/Two").size() == 2);

  static_cast<void>(workspace.MoveBack(move));
  CHECK(workspace.Notes() == Ids{"a/Two", "b/Three", "One", "Other"});
  CHECK(workspace.Read("Other") == "[[a/Two]] and [[b/Three]]\n");
  CHECK(workspace.Backlinks("a/Two").size() == 2);
}

TEST_CASE("notes that cannot all move stay where they were") {
  const TemporaryDirectory directory;
  Write(directory, "One", "1");
  Write(directory, "a/Two", "2");
  Write(directory, "b/Two", "other");
  mandua::Workspace workspace(directory.Path());
  const auto before = workspace.Notes();

  CHECK_THROWS_AS(workspace.MoveNotes({"One", "a/Two"}, "b"),
                  std::invalid_argument);
  CHECK_THROWS_AS(workspace.MoveNotes({"a/Two", "b/Two"}, "c"),
                  std::invalid_argument);
  CHECK_THROWS_AS(workspace.MoveNotes({"One", "none"}, "c"),
                  std::invalid_argument);
  CHECK(workspace.Notes() == before);
  CHECK(workspace.Read("b/Two") == "other");
  static_cast<void>(workspace.MoveNotes({"a/Two"}, ""));
  CHECK(workspace.Read("Two") == "2");
  // Those that are there already do not count.
  CHECK(workspace.MoveNotes({"b/Two", "One"}, "b").notes.size() == 1);
  CHECK(workspace.Read("b/One") == "1");
}
