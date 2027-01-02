#include "mandua/note_history.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "test_directory.h"

namespace {

using mandua::FindPlace;
using mandua::NoteHistory;
using mandua::NotePlace;
using mandua::PlaceIn;
using std::chrono::milliseconds;

const auto kStart = NoteHistory::Clock::now();

NotePlace At(const std::string& id, std::size_t line = 0) {
  return {id, line, 0, ""};
}

// Notes that are there, and where a step leads, as "note:line".
struct Notes {
  Notes() {
    for (const char* id : {"a", "b", "c", "d"}) Write(id);
  }

  void Write(const std::string& id) const {
    std::ofstream(temporary.Path() / (id + ".md")) << "x\n";
  }

  static std::string Name(const std::optional<NotePlace>& place) {
    return place ? place->id + ":" + std::to_string(place->line) : "";
  }

  std::string Back(const std::optional<NotePlace>& here) {
    return Name(history.Back(here, temporary.Path()));
  }

  std::string Forward(const std::optional<NotePlace>& here) {
    return Name(history.Forward(here, temporary.Path()));
  }

  TemporaryDirectory temporary;
  NoteHistory history;
};

}  // namespace

TEST_CASE("history: a place is found again after changes around it") {
  const std::string text = "one\ntwo\n\nthree\ntwo";
  const auto place = PlaceIn("n", text, 5);
  CHECK(place.line == 1);
  CHECK(place.column == 1);
  CHECK(place.text == "two");
  for (std::size_t at = 0; at <= text.size(); ++at) {
    CHECK(FindPlace(text, PlaceIn("n", text, at)) == at);
  }
  CHECK(FindPlace("new\nnew\none\ntwo\n", place) == 13);
  // The nearest, of several that say the same.
  CHECK(FindPlace("two\n1\n2\n3\ntwo\n", place) == 1);
  // The line with its number, if none says the same, or the last one.
  CHECK(FindPlace("one\nchanged\nthree\n", place) == 4);
  CHECK(FindPlace("gone", place) == 0);
  CHECK(FindPlace("", place) == 0);
  CHECK(PlaceIn("n", "one", 99).column == 3);
}

TEST_CASE("history: it goes back and forward through what was left") {
  Notes notes;
  CHECK(notes.Back(At("a")).empty());
  notes.history.Leave(At("a", 7));
  notes.history.Leave(At("b", 9));
  CHECK(notes.Forward(At("c", 1)).empty());
  // To where the user was, and not where the note had opened.
  CHECK(notes.Back(At("c", 3)) == "b:9");
  CHECK(notes.Back(At("b", 20)) == "a:7");
  CHECK(notes.Back(At("a", 7)).empty());
  CHECK(notes.Forward(At("a", 7)) == "b:20");
  CHECK(notes.Forward(At("b", 20)) == "c:3");
  CHECK(notes.Forward(At("c", 3)).empty());
  CHECK(notes.Back(At("c", 3)) == "b:20");
  // Another jump drops what was forward.
  notes.history.Leave(At("b", 20));
  CHECK(notes.Forward(At("d")).empty());
  CHECK(notes.Back(At("d")) == "b:20");
  CHECK(notes.Back(At("b", 20)) == "a:7");
}

TEST_CASE("history: the same place is there once") {
  Notes notes;
  notes.history.Leave(At("a", 1));
  notes.history.Leave(At("a", 1));
  notes.history.Leave(At("b"));
  notes.history.Leave(At("c"));
  // Where the user already is, it is no step.
  CHECK(notes.Back(At("c")) == "b:0");
  CHECK(notes.Back(At("b")) == "a:1");
  CHECK(notes.Back(At("a", 1)).empty());
}

TEST_CASE("history: in a note, only another line is a jump") {
  Notes notes;
  notes.history.LeaveFor(At("a", 2), At("a", 2));
  CHECK(notes.Back(At("a", 30)).empty());
  notes.history.LeaveFor(At("a", 2), At("a", 30));
  CHECK(notes.Back(At("a", 30)) == "a:2");
  // Staying drops nothing either.
  notes.history.LeaveFor(At("a", 2), At("a", 2));
  CHECK(notes.Forward(At("a", 2)) == "a:30");
}

TEST_CASE("history: notes passed by in a list do not count") {
  Notes notes;
  notes.history.Leave(At("a"), /*glance=*/true, kStart);
  notes.history.Leave(At("b"), /*glance=*/true, kStart + milliseconds(300));
  // This one was read.
  notes.history.Leave(At("c"), /*glance=*/true, kStart + milliseconds(5000));
  CHECK(notes.Back(At("d")) == "c:0");
  CHECK(notes.Back(At("c")) == "a:0");
  // What is left by a link counts, however soon.
  notes.history.Leave(At("a"), /*glance=*/true, kStart);
  notes.history.Leave(At("b"), /*glance=*/false, kStart + milliseconds(1));
  CHECK(notes.Back(At("c")) == "b:0");
}

TEST_CASE("history: it follows renamed notes and passes over those gone") {
  Notes notes;
  notes.history.Leave(At("a", 4));
  notes.history.Leave(At("b", 5));
  notes.history.Leave(At("c", 6));
  const auto root = notes.temporary.Path();
  std::filesystem::rename(root / "a.md", root / "new.md");
  notes.history.Rename({{"a", "new"}});
  std::filesystem::remove(root / "b.md");
  std::filesystem::remove(root / "c.md");
  CHECK(notes.Back(At("d")) == "new:4");
  // One that came back from the trash has its turn again.
  notes.Write("b");
  CHECK(notes.Forward(At("new", 4)) == "b:5");
  CHECK(notes.Forward(At("b", 5)) == "d:0");
  // With all of them gone there is nowhere to go, and nothing changes.
  std::filesystem::remove(root / "b.md");
  std::filesystem::remove(root / "new.md");
  CHECK(notes.Back(At("d")).empty());
  notes.Write("b");
  CHECK(notes.Back(std::nullopt) == "b:5");
}

TEST_CASE("history: names can change places") {
  Notes notes;
  notes.history.Leave(At("a"));
  notes.history.Leave(At("b"));
  notes.history.Rename({{"a", "b"}, {"b", "a"}});
  CHECK(notes.Back(At("c")) == "a:0");
  CHECK(notes.Back(At("a")) == "b:0");
}

TEST_CASE("history: it has a limit") {
  Notes notes;
  for (std::size_t i = 0; i < 2 * NoteHistory::kMost; ++i) {
    notes.history.Leave(At("a", i));
  }
  std::size_t steps = 0;
  std::string last;
  auto here = At("b");
  while (auto place = notes.history.Back(here, notes.temporary.Path())) {
    here = *place;
    last = Notes::Name(here);
    ++steps;
  }
  CHECK(steps == NoteHistory::kMost);
  CHECK(last == "a:100");
}
