// A folder of notes that goes is missed, and never made again empty.

#include <filesystem>
#include <fstream>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"
#include "mandua/notes_folder.h"
#include "mandua/places.h"
#include "mandua/recent_notes.h"
#include "mandua/workspace.h"

#include "test_directory.h"

namespace fs = std::filesystem;

namespace {

// Puts back where the program keeps things, whatever happens.
class OwnPlaces {
 public:
  explicit OwnPlaces(const fs::path& home) : before_(mandua::CurrentPlaces()) {
    mandua::Places places = before_;
    places.home = home;
    places.config = home / "config";
    mandua::SetPlaces(places);
  }
  ~OwnPlaces() { mandua::SetPlaces(before_); }
  OwnPlaces(const OwnPlaces&) = delete;
  OwnPlaces& operator=(const OwnPlaces&) = delete;

 private:
  mandua::Places before_;
};

TEST_CASE("a folder that had notes is missed, also if an empty one is left") {
  const TemporaryDirectory at;
  const OwnPlaces places(at.Path());
  const auto notes = at.Path() / "disk/notes";
  CHECK_FALSE(mandua::IsMissing(notes));
  fs::create_directories(notes);
  // With nothing in it there is nothing to miss.
  mandua::KeepNotesFolder(notes);
  CHECK_FALSE(mandua::IsMissing(notes));
  std::ofstream(notes / "a.md") << "text";
  mandua::KeepNotesFolder(notes);
  mandua::KeepNotesFolder(notes);
  CHECK_FALSE(mandua::IsMissing(notes));

  fs::rename(notes, at.Path() / "elsewhere");
  CHECK(mandua::IsMissing(notes));
  CHECK(mandua::IsMissing(notes / ""));
  fs::create_directories(notes);
  CHECK(mandua::IsMissing(notes));
  CHECK(mandua::TellMissing(notes).find("Nothing was deleted") !=
        std::string::npos);
  CHECK_THROWS(mandua::Workspace(notes));
  // What else is remembered stays.
  mandua::RememberNotesFolder(at.Path() / "other");
  CHECK(mandua::IsMissing(notes));
  // Somebody may want it as it is.
  CHECK(mandua::LookAtFolder(notes) == 0);
  mandua::RememberNotesFolder(notes);
  CHECK_FALSE(mandua::IsMissing(notes));
  mandua::Workspace(notes).Create("new");
}

TEST_CASE("what goes while it is open is not made again, and comes back") {
  const TemporaryDirectory at;
  const OwnPlaces places(at.Path());
  const auto notes = at.Path() / "notes";
  mandua::Workspace workspace(notes);
  workspace.Create("a");
  mandua::KeepNotesFolder(notes);
  const auto before = workspace.Read("a").value();
  fs::rename(notes, at.Path() / "away");

  std::string why;
  try {
    workspace.Save("a", before, before + "typed");
  } catch (const mandua::WriteError& error) {
    why = error.what();
  }
  CHECK(why == "its folder is not there");
  CHECK_THROWS(workspace.Create("b"));
  mandua::RememberNote(notes, "a");
  CHECK_FALSE(fs::exists(notes));

  fs::rename(at.Path() / "away", notes);
  CHECK_FALSE(workspace.Save("a", before, before + "typed").conflict);
  CHECK(workspace.Read("a") == before + "typed");
}

}  // namespace
