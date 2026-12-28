#include <filesystem>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>

#include "mandua/trash.h"

#include "bench.h"

namespace mandua::testing {
namespace {

const Event kAltDelete = Event::Special("\x1b[3;3~");

std::size_t Count(const Bench& bench) {
  return ListTrash(bench.temporary.Path()).size();
}

// Two notes in the trash, the second one the latest, and one that stays.
struct Trashed {
  Trashed() : bench("n\n") {
    Write(bench, "work/plan.md", "The **plan**\n");
    Write(bench, "boiler.md", "# Boiler\n\nCall about it\n");
    for (const auto* note : {"plan", "boiler"}) {
      OpenNote(bench, note);
      Command(bench, "Move to Trash");
    }
    bench.Press(kAltDelete);
  }

  Bench bench;
};

}  // namespace

TEST_CASE("trash: a note goes without a question and is back with one key") {
  Bench bench("n\n");
  Write(bench, "a.md", "a\n");
  OpenNote(bench, "a");
  Command(bench, "Move to Trash");
  CHECK(Count(bench) == 1);
  CHECK(Says(bench, "Moved to the trash: a  u undo"));
  Type(bench.tui, "u");
  CHECK(Count(bench) == 0);
  CHECK(Disk(bench, "a.md") == "a\n");
}

TEST_CASE("trash: it is listed, read and restored") {
  Trashed there;
  auto& bench = there.bench;
  CHECK(Says(bench, "Today"));
  CHECK(Says(bench, "boiler"));
  CHECK(Says(bench, "Call about it"));
  Type(bench.tui, "j");
  CHECK(Says(bench, "The plan"));
  CHECK(Says(bench, "Was"));
  Type(bench.tui, "u");
  CHECK(Says(bench, "Restored work/plan"));
  CHECK(Disk(bench, "work/plan.md") == "The **plan**\n");
  CHECK(Count(bench) == 1);
  bench.Press(Event::Escape);
  CHECK(Says(bench, "plan"));
  CHECK_FALSE(Says(bench, "Today"));
}

TEST_CASE("trash: erasing asks, and only yes does it") {
  Trashed there;
  auto& bench = there.bench;
  Type(bench.tui, "d");
  CHECK(Says(bench, "Erase \"boiler\""));
  bench.Press(Event::Return);
  CHECK(Count(bench) == 2);
  Type(bench.tui, "dy");
  CHECK(Count(bench) == 1);
  CHECK(Says(bench, "Erased from this computer: 1 thing"));
  Type(bench.tui, "e");
  CHECK(Says(bench, "Erase everything"));
  bench.Press(Event::Escape);
  CHECK(Count(bench) == 1);
  Type(bench.tui, "ey");
  CHECK(Count(bench) == 0);
  CHECK(Says(bench, "The trash is empty"));
  CHECK(Disk(bench, "n.md") == "n\n");
}

TEST_CASE("trash: several at once, and finding one") {
  Trashed there;
  auto& bench = there.bench;
  SECTION("marked") {
    Type(bench.tui, "  ");
    CHECK(Says(bench, "2 selected"));
    Type(bench.tui, "u");
    CHECK(Says(bench, "Restored 2 things"));
    CHECK(Count(bench) == 0);
  }
  SECTION("found") {
    Type(bench.tui, "/planó");
    CHECK(Says(bench, "No matches"));
    bench.Press(Event::Backspace);
    CHECK(Says(bench, "plan"));
    CHECK_FALSE(Says(bench, "boiler"));
    bench.Press(Event::Return);
    // Emptying is about all of it.
    Type(bench.tui, "ey");
    CHECK(Count(bench) == 0);
  }
  SECTION("with the mouse") {
    Click(bench, "plan");
    CHECK(Says(bench, "Was"));
  }
}

TEST_CASE("trash: how long things stay is chosen in the settings") {
  Trashed there;
  auto& bench = there.bench;
  const Workspace workspace(bench.temporary.Path());
  CHECK(Says(bench, "Nothing"));
  bench.Press(Event::Escape);
  Type(bench.tui, ",");
  // Up to it from the last row.
  for (int i = 0; i < 40; ++i) bench.Press(Event::ArrowDown);
  bench.Press(Event::ArrowUp);
  CHECK(Says(bench, "Only when I say so"));
  bench.Press(Event::ArrowRight);
  CHECK(workspace.TrashDays() == 7);
  CHECK(Says(bench, "After 7 days"));
  CHECK(Says(bench, "2 things will be erased"));
  bench.Press(Event::ArrowLeft);
  CHECK_FALSE(workspace.TrashDays());
  bench.Press(Event::ArrowLeft);
  CHECK(workspace.TrashDays() == 365);
  Type(bench.tui, "45");
  CHECK(workspace.TrashDays() == 45);
  bench.Press(Event::ArrowRight);
  CHECK(workspace.TrashDays() == 90);
  Type(bench.tui, "7");
  bench.Press(Event::Escape);
  Type(bench.tui, "D");
  CHECK(Says(bench, "7 days left"));
  CHECK_FALSE(Says(bench, "Nothing"));
}

}  // namespace mandua::testing
