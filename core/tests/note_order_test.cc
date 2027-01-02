#include "mandua/note_order.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/workspace.h"

#include "test_directory.h"

namespace {

using Ids = std::vector<std::string>;
using mandua::NoteDates;
using mandua::NoteOrder;
using mandua::SortNotes;

// Sorts them from several shuffles, which all have to end the same.
Ids Sorted(Ids ids, NoteOrder order = NoteOrder::kName,
           const NoteDates& dates = {}) {
  std::mt19937 chance(7);  // NOLINT: the same each time.
  Ids first = ids;
  SortNotes(first, order, dates);
  for (int i = 0; i < 20; ++i) {
    std::shuffle(ids.begin(), ids.end(), chance);
    Ids again = ids;
    SortNotes(again, order, dates);
    REQUIRE(again == first);
  }
  return first;
}

std::filesystem::file_time_type DaysAgo(int days) {
  return std::filesystem::file_time_type::clock::now() -
         std::chrono::hours(24 * days);
}

void Write(const std::filesystem::path& file, int days) {
  std::filesystem::create_directories(file.parent_path());
  std::ofstream(file) << "text\n";
  std::filesystem::last_write_time(file, DaysAgo(days));
}

}  // namespace

TEST_CASE("names are in the order in which people read them") {
  for (const Ids& names : {
           Ids{"Chapter 1", "Chapter 2", "Chapter 10", "Chapter 10b"},
           Ids{"7", "07", "007", "8"},
           Ids{"v1.2", "v1.10", "v2"},
           Ids{"99999999999999999999998", "99999999999999999999999",
               "100000000000000000000000"},
           Ids{"2026-12", "2027-01", "note", "Zebra"},
           Ids{"nube", "nz", "Ñandú", "n\u0303u", "oso"},
           Ids{"Apple", "árbol", "Árbol 2", "Banana"},
           Ids{"b/2", "b/10", "c/", "a", "b"},
       }) {
    CHECK(Sorted(names) == names);
  }
}

TEST_CASE("names go backwards, with folders still first") {
  CHECK(Sorted({"a/1", "a/2", "b/", "c", "d"}, NoteOrder::kNameBackwards) ==
        Ids{"b/", "a/2", "a/1", "d", "c"});
}

TEST_CASE("by last change, folders are as new as their newest note") {
  NoteDates dates{{"old/deep/x", DaysAgo(1)},
                  {"old/y", DaysAgo(50)},
                  {"mid/z", DaysAgo(3)},
                  {"a", DaysAgo(2)},
                  {"b", DaysAgo(0)}};
  mandua::DateFolders(dates);
  CHECK((dates.at("old/") == dates.at("old/deep/x")));
  const Ids ids{"old/deep/x", "old/y", "mid/z", "a", "b", "empty/", "also/"};
  CHECK(Sorted(ids, NoteOrder::kNewest, dates) ==
        Ids{"old/deep/x", "old/y", "mid/z", "also/", "empty/", "b", "a"});
  CHECK(Sorted(ids, NoteOrder::kOldest, dates) ==
        Ids{"mid/z", "old/deep/x", "old/y", "also/", "empty/", "a", "b"});
}

TEST_CASE("equal dates go by name in both directions") {
  const auto day = DaysAgo(4);
  const NoteDates dates{{"n2", day}, {"n10", day}, {"a", day}};
  for (const auto order : {NoteOrder::kNewest, NoteOrder::kOldest}) {
    CHECK(Sorted({"n10", "a", "n2"}, order, dates) == Ids{"a", "n2", "n10"});
  }
}

TEST_CASE("an unknown order is the usual one") {
  CHECK(mandua::NoteOrderOf("oldest").order == NoteOrder::kOldest);
  CHECK(mandua::NoteOrderOf("size").order == NoteOrder::kName);
}

TEST_CASE("the list and a search in it follow the order") {
  const TemporaryDirectory directory;
  Write(directory.Path() / "work/Plan.md", 9);
  Write(directory.Path() / "Zoo.md", 1);
  Write(directory.Path() / "Apple.md", 5);
  mandua::Workspace workspace(directory.Path());
  workspace.CreateFolder("new");
  const auto newest = workspace.Listed("", NoteOrder::kNewest);
  CHECK(newest.ids == Ids{"work/Plan", "new/", "Zoo", "Apple"});
  CHECK((newest.dates.at("work/") == newest.dates.at("work/Plan")));
  // What a search finds is in no folder.
  CHECK(workspace.Listed("text", NoteOrder::kOldest).ids ==
        Ids{"work/Plan", "Apple", "Zoo"});
  CHECK(workspace.Listed("text", NoteOrder::kNewest).ids ==
        Ids{"Zoo", "Apple", "work/Plan"});
  CHECK(workspace.Listed("text", NoteOrder::kName).ids ==
        Ids{"Apple", "work/Plan", "Zoo"});
  CHECK(workspace.Listed("text", NoteOrder::kNameBackwards).ids ==
        Ids{"Zoo", "work/Plan", "Apple"});
  CHECK(workspace.Listed("", NoteOrder::kNameBackwards).ids ==
        Ids{"work/Plan", "new/", "Zoo", "Apple"});
  CHECK(workspace.Listed("", NoteOrder::kName).dates.empty());
}

TEST_CASE("correcting the links to a renamed note does not make a note new") {
  const TemporaryDirectory directory;
  Write(directory.Path() / "Plan.md", 5);
  Write(directory.Path() / "Other.md", 3);
  std::ofstream(directory.Path() / "Linking.md", std::ios::binary)
      << "See [[Plan]].\n";
  std::filesystem::last_write_time(directory.Path() / "Linking.md", DaysAgo(9));
  mandua::Workspace workspace(directory.Path());
  // The index knows the note as it was.
  REQUIRE(workspace.Backlinks("Plan").size() == 1);
  static_cast<void>(workspace.Rename("Plan", "Goal"));
  CHECK(workspace.Read("Linking") == "See [[Goal]].\n");
  CHECK(workspace.Listed("", NoteOrder::kNewest).ids ==
        Ids{"Other", "Goal", "Linking"});
  CHECK(workspace.Backlinks("Goal").size() == 1);
  // With the same length it is only told by its date.
  CHECK(workspace.Notes("see goal") == Ids{"Linking"});
}

TEST_CASE("ten thousand notes are put in order at once", "[time]") {
  const TemporaryDirectory directory;
  for (int i = 0; i < 10000; ++i) {
    const auto folder = directory.Path() / ("Part " + std::to_string(i / 50));
    if (i % 50 == 0) std::filesystem::create_directories(folder);
    std::ofstream(folder / ("Note árbol " + std::to_string(i) + ".md")) << i;
  }
  mandua::Workspace workspace(directory.Path());
  for (const auto order : {NoteOrder::kName, NoteOrder::kNewest}) {
    std::chrono::duration<double, std::milli> best{1e9};
    for (int i = 0; i < 5; ++i) {
      const auto start = std::chrono::steady_clock::now();
      CHECK(workspace.Listed("", order).ids.size() == 10000);
      best = std::min<std::chrono::duration<double, std::milli>>(
          best, std::chrono::steady_clock::now() - start);
    }
    CAPTURE(best.count());
    CHECK(best.count() < 100);
  }
}
