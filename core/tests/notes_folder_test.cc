#include "mandua/notes_folder.h"

#include <filesystem>
#include <stdexcept>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/places.h"

#include "test_directory.h"

namespace fs = std::filesystem;

TEST_CASE("a folder is looked at before it is used for notes") {
  const TemporaryDirectory folder;
  const auto notes = folder.Path() / "notes";
  fs::create_directories(notes / "deep");
  mandua::WriteFileAtomically(notes / "a.md", "a");
  mandua::WriteFileAtomically(notes / "deep/b.md", "b");
  mandua::WriteFileAtomically(notes / "photo.png", "c");
  CHECK(mandua::LookAtFolder(notes) == 2);
  // Nothing is written in one that may not be chosen.
  CHECK_FALSE(fs::exists(notes / ".mandua"));

  CHECK_THROWS_AS(mandua::LookAtFolder(notes / "gone"), std::invalid_argument);
  CHECK_FALSE(fs::exists(notes / "gone"));
  CHECK_THROWS_AS(mandua::LookAtFolder(notes / "a.md"), std::invalid_argument);
  CHECK_THROWS_AS(mandua::LookAtFolder(notes.root_path()),
                  std::invalid_argument);
  if (fs::is_directory(mandua::CurrentPlaces().home)) {
    CHECK_THROWS_AS(mandua::LookAtFolder(mandua::CurrentPlaces().home),
                    std::invalid_argument);
  }
}

TEST_CASE("a path can be typed from the home directory") {
  const auto& home = mandua::CurrentPlaces().home;
  CHECK(mandua::TypedPath("~/notes") == fs::absolute(home) / "notes");
  CHECK(mandua::TypedPath("/a/../b") == fs::absolute("/b"));
  CHECK(mandua::TypedPath("notes") == fs::current_path() / "notes");
}
