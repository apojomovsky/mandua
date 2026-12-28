#include "mandua/trash.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/workspace.h"

#include "test_directory.h"

namespace fs = std::filesystem;
using mandua::EraseFromTrash;
using mandua::ListTrash;
using mandua::MoveToTrash;
using mandua::RestoreFromTrash;

namespace {

void Write(const fs::path& file, const std::string& text) {
  fs::create_directories(file.parent_path());
  std::ofstream(file, std::ios::binary) << text;
}

std::string Read(const fs::path& file) {
  std::ifstream stream(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(stream), {}};
}

std::vector<std::string> Paths(const fs::path& root) {
  std::vector<std::string> paths;
  for (const auto& thing : ListTrash(root)) {
    paths.push_back(thing.path + (thing.folder ? "/" : ""));
  }
  return paths;
}

using Strings = std::vector<std::string>;

}  // namespace

TEST_CASE("a note is never mixed with a folder deleted before") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  mandua::Workspace workspace(root);
  workspace.Create("work/Old");
  const auto folder = workspace.TrashFolder("work");
  workspace.Create("work/New");
  const auto note = workspace.Trash("work/New");
  REQUIRE(note);
  CHECK(Paths(root) == Strings{"work/New.md", "work/"});

  SECTION("erasing the folder leaves the note") {
    CHECK(workspace.EraseTrashed(folder));
    CHECK(Paths(root) == Strings{"work/New.md"});
    CHECK(workspace.RestoreTrashed(*note)->path == "work/New");
  }
  SECTION("restoring the folder brings only what it had") {
    workspace.RemoveFolder("work");
    CHECK(workspace.RestoreTrashed(folder)->path == "work");
    CHECK(workspace.Notes() == Strings{"work/Old"});
    CHECK(Paths(root) == Strings{"work/New.md"});
  }
}

TEST_CASE("the trash tells what was where, when and by whom") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  CHECK(ListTrash(root).empty());
  CHECK_FALSE(mandua::HasTrash(root));
  Write(root / "assets/a.png", "picture");
  Write(root / "Notas/Año.md", "x");
  const auto before = std::chrono::floor<std::chrono::seconds>(
      std::chrono::system_clock::now());
  MoveToTrash(root, "assets/a.png", true);
  MoveToTrash(root, "Notas/Año.md");
  const auto things = ListTrash(root);
  REQUIRE(things.size() == 2);
  CHECK(mandua::HasTrash(root));
  CHECK(things[0].path == "Notas/Año.md");
  CHECK_FALSE(things[0].elsewhere);
  CHECK(things[1].path == "assets/a.png");
  CHECK(things[1].elsewhere);
  for (const auto& thing : things) {
    CHECK_FALSE(thing.folder);
    REQUIRE(thing.deleted);
    CHECK(*thing.deleted >= before);
    CHECK(*thing.deleted <= std::chrono::system_clock::now());
  }
  CHECK_THROWS_AS(MoveToTrash(root, "none.md"), std::runtime_error);
  CHECK(ListTrash(root).size() == 2);
}

TEST_CASE("restoring replaces nothing and repeats nothing") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  Write(root / "f/a.b.png", "one");
  const auto id = MoveToTrash(root, "f/a.b.png");
  SECTION("another has its name") {
    Write(root / "f/a.b.png", "two");
    CHECK(RestoreFromTrash(root, id)->path == "f/a.b-2.png");
    CHECK(Read(root / "f/a.b.png") == "two");
    CHECK(Read(root / "f/a.b-2.png") == "one");
  }
  SECTION("it is there already") {
    Write(root / "f/a.b.png", "one");
    const auto back = RestoreFromTrash(root, id);
    REQUIRE(back);
    CHECK(back->already);
    CHECK(back->path == "f/a.b.png");
    CHECK_FALSE(fs::exists(root / "f/a.b-2.png"));
  }
  SECTION("its folder is gone") {
    fs::remove(root / "f");
    CHECK(RestoreFromTrash(root, id)->path == "f/a.b.png");
  }
  CHECK(ListTrash(root).empty());
  CHECK_FALSE(RestoreFromTrash(root, id));
  CHECK_FALSE(EraseFromTrash(root, id));
}

TEST_CASE("folders are never joined") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  Write(root / "v1.2/a.md", "one");
  const auto id = MoveToTrash(root, "v1.2");
  Write(root / "v1.2/b.md", "two");
  CHECK(RestoreFromTrash(root, id)->path == "v1.2-2");
  CHECK(Read(root / "v1.2-2/a.md") == "one");
}

TEST_CASE("what cannot be restored stays in the trash") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  Write(root / "f/a.md", "one");
  const auto id = MoveToTrash(root, "f/a.md");
  fs::remove(root / "f");
  SECTION("a file is where its folder was") {
    Write(root / "f", "file");
  }
  SECTION("a link leads elsewhere") {
    fs::create_directories(root / ".outside");
    fs::create_directory_symlink(root / ".outside", root / "f");
  }
  CHECK_THROWS_AS(RestoreFromTrash(root, id), std::runtime_error);
  CHECK(Paths(root) == Strings{"f/a.md"});
  CHECK_FALSE(fs::exists(root / ".outside/a.md"));
}

TEST_CASE("a deletion without its record is still whole") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  Write(root / "f/a.md", "one");
  Write(root / "g/h/b.md", "two");
  Write(root / "g/h/c.md", "three");
  const auto note = MoveToTrash(root, "f/a.md");
  const auto folder = MoveToTrash(root, "g/h");
  fs::remove(root / ".trash" / note / "about");
  std::ofstream(root / ".trash" / folder / "about") << "path\t../../out\n";
  CHECK(Paths(root) == Strings{"g/h/", "f/a.md"});
}

TEST_CASE("nobody but a deletion can be named") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  Write(root / "a.md", "one");
  Write(root / ".trash/old.md", "old");
  for (const auto* id : {"", ".", "..", "../a.md", "old.md", "none"}) {
    INFO(id);
    CHECK_FALSE(EraseFromTrash(root, id));
    CHECK_FALSE(RestoreFromTrash(root, id));
  }
  CHECK(Read(root / "a.md") == "one");
  CHECK(Read(root / ".trash/old.md") == "old");
}

TEST_CASE("erasing does not follow links") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  Write(root / ".outside/a.md", "one");
  Write(root / "f/b.md", "two");
  fs::create_directory_symlink(root / ".outside", root / "f/link");
  const auto id = MoveToTrash(root, "f");
  CHECK(EraseFromTrash(root, id));
  CHECK(ListTrash(root).empty());
  CHECK(fs::is_empty(root / ".trash"));
  CHECK(Read(root / ".outside/a.md") == "one");
}

TEST_CASE("the trash of an earlier version is taken in") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  Write(root / ".trash/work/a.md", "in the folder");
  Write(root / ".trash/work/.hidden", "too");
  Write(root / ".trash/Plan-2.md", "second");
  Write(root / ".trash/f/Plan.md", "first");
  Write(root / ".trash/pictures/x.png", "picture");
  Write(root / ".trash/loose/.secret", "hidden");
  Write(root / ".mandua/trashed",
        "Plan-2.md\tPlan.md\nwork\tprojects/work/\ngone.md\tgone.md\n");
  Write(root / "new.md", "new");
  MoveToTrash(root, "new.md");
  const auto things = ListTrash(root);
  REQUIRE(things.size() == 5);
  CHECK(things[0].path == "new.md");
  CHECK(things[1].path == "Plan.md");
  CHECK(things[2].path == "projects/work");
  CHECK(things[2].folder);
  for (std::size_t i = 1; i < things.size(); ++i) {
    CHECK_FALSE(things[i].deleted);
  }
  CHECK(ListTrash(root).size() == 5);
  CHECK_FALSE(fs::exists(root / ".trash/work"));
  // What cannot be shown is kept.
  CHECK(Read(root / ".trash/loose/.secret") == "hidden");
  CHECK(RestoreFromTrash(root, things[1].id)->path == "Plan.md");
  CHECK(Read(root / "Plan.md") == "second");
  CHECK(RestoreFromTrash(root, things[2].id));
  CHECK(Read(root / "projects/work/.hidden") == "too");
}

TEST_CASE("a trash of thousands is listed at once") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  for (int i = 0; i < 2000; ++i) {
    Write(root / "a.md", "x");
    MoveToTrash(root, "a.md");
  }
  const auto start = std::chrono::steady_clock::now();
  CHECK(ListTrash(root).size() == 2000);
  // Far more than it takes, as other tests run meanwhile.
  CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(2));
}
