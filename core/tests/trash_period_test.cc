#include "mandua/trash_period.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mandua/trash.h"
#include "mandua/trash_view.h"
#include "mandua/workspace.h"

#include "test_directory.h"

namespace fs = std::filesystem;
using mandua::AddDays;
using mandua::CheckTrash;
using mandua::Day;
using mandua::SetTrashDays;
using mandua::TrashDays;
using mandua::TrashMarks;

namespace {

// A folder with one note deleted today, and what day that is.
struct Bin {
  Bin() {
    mandua::Workspace workspace(Root());
    workspace.Create("a");
    id = workspace.Trash("a").value();
  }

  const fs::path& Root() const { return temporary.Path(); }

  bool There() const { return mandua::HasTrash(Root()); }

  // A day counted from the deletion.
  Day On(int days) const { return AddDays(start, days); }

  TemporaryDirectory temporary;
  Day start = mandua::Now().day;
  std::string id;
};

void Write(const fs::path& file, const std::string& text) {
  fs::create_directories(file.parent_path());
  std::ofstream(file, std::ios::binary) << text;
}

}  // namespace

TEST_CASE("nothing is erased unless a period was chosen and can be read") {
  const Bin bin;
  const auto file = bin.Root() / ".mandua/trash";
  const auto check_all = [&] {
    for (int day = 0; day < 9000; day += 100)
      CheckTrash(bin.Root(), bin.On(day));
  };
  CHECK_FALSE(TrashDays(bin.Root()));
  check_all();
  CHECK(bin.There());
  for (const auto* text :
       {"", "days\t7", "days\t6\n", "days\t0\n", "days\t-30\n", "days\t30x\n",
        "days\t3651\n", "days\t\n", "nonsense\n", "days\t30\nwhat\t1\n",
        "checked\t2026-12-28\n", "days\t7\nchecked\tnever\n",
        "days\t7\nerase\tx\n", "days\t99999999999999\n"}) {
    INFO(text);
    Write(file, text);
    CHECK_FALSE(TrashDays(bin.Root()));
    check_all();
    CHECK(bin.There());
  }
  // Choosing again makes it whole.
  SetTrashDays(bin.Root(), 30);
  CHECK(TrashDays(bin.Root()) == 30);
  SetTrashDays(bin.Root(), std::nullopt);
  CHECK_FALSE(fs::exists(file));
  CHECK_THROWS_AS(SetTrashDays(bin.Root(), 6), std::invalid_argument);
  CHECK_THROWS_AS(SetTrashDays(bin.Root(), 3651), std::invalid_argument);
}

TEST_CASE("things are erased on their day if they were marked a week before") {
  const Bin bin;
  SetTrashDays(bin.Root(), 30);
  for (int day = 0; day < 23; ++day) {
    CHECK(CheckTrash(bin.Root(), bin.On(day)) == 0);
    CHECK(TrashMarks(bin.Root()).empty());
  }
  CheckTrash(bin.Root(), bin.On(23));
  CHECK(TrashMarks(bin.Root()).at(bin.id) == bin.On(30));
  // Looking again puts nothing off.
  CHECK(CheckTrash(bin.Root(), bin.On(29)) == 0);
  CHECK(bin.There());
  CHECK(CheckTrash(bin.Root(), bin.On(30)) == 1);
  CHECK_FALSE(bin.There());
  CheckTrash(bin.Root(), bin.On(31));
  CHECK(TrashMarks(bin.Root()).empty());
}

TEST_CASE("what no check saw in time has a week from the first that does") {
  const Bin bin;
  SetTrashDays(bin.Root(), 30);
  CHECK(CheckTrash(bin.Root(), bin.On(400)) == 0);
  CHECK(TrashMarks(bin.Root()).at(bin.id) == bin.On(407));
  CHECK(CheckTrash(bin.Root(), bin.On(406)) == 0);
  CHECK(CheckTrash(bin.Root(), bin.On(407)) == 1);
}

TEST_CASE("changing the period gives a week again, and going back saves all") {
  const Bin bin;
  SetTrashDays(bin.Root(), 90);
  CheckTrash(bin.Root(), bin.On(40));
  SetTrashDays(bin.Root(), 7);
  CHECK(CheckTrash(bin.Root(), bin.On(40)) == 0);
  CHECK(TrashMarks(bin.Root()).at(bin.id) == bin.On(47));
  // The same again changes nothing.
  SetTrashDays(bin.Root(), 7);
  CHECK(TrashMarks(bin.Root()).size() == 1);
  SECTION("going back") {
    SetTrashDays(bin.Root(), 90);
    CHECK(CheckTrash(bin.Root(), bin.On(47)) == 0);
    CHECK(TrashMarks(bin.Root()).empty());
  }
  SECTION("for ever") {
    SetTrashDays(bin.Root(), std::nullopt);
    CHECK(CheckTrash(bin.Root(), bin.On(47)) == 0);
  }
  SECTION("leaving it") {
    CHECK(CheckTrash(bin.Root(), bin.On(47)) == 1);
    return;
  }
  CHECK(bin.There());
}

TEST_CASE("a wrong clock erases nothing that was not marked") {
  using std::chrono::year;
  const Bin bin;
  SetTrashDays(bin.Root(), 30);
  const Day old{year(1970), std::chrono::January, std::chrono::day(1)};
  CHECK(CheckTrash(bin.Root(), old) == 0);
  const Day far{year(2099), std::chrono::January, std::chrono::day(1)};
  CHECK(CheckTrash(bin.Root(), far) == 0);
  CHECK(bin.There());
  // Once it is right, it goes on as if that had never been.
  CHECK(CheckTrash(bin.Root(), bin.On(1)) == 0);
  CHECK(TrashMarks(bin.Root()).empty());
  CheckTrash(bin.Root(), bin.On(23));
  CHECK(CheckTrash(bin.Root(), bin.On(30)) == 1);
}

TEST_CASE("for what was deleted at an unknown time, days count from now") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  Write(root / ".trash/old.md", "x");
  const Day today = mandua::Now().day;
  SetTrashDays(root, 30);
  CheckTrash(root, today);
  CHECK(TrashMarks(root).empty());
  CheckTrash(root, AddDays(today, 25));
  CHECK(TrashMarks(root).begin()->second == AddDays(today, 32));
  CHECK(CheckTrash(root, AddDays(today, 31)) == 0);
  CHECK(CheckTrash(root, AddDays(today, 32)) == 1);
}

TEST_CASE("the trash tells what will be erased, and when") {
  const Bin bin;
  mandua::Workspace workspace(bin.Root());
  workspace.SetTrashDays(7);
  CHECK(workspace.TrashDays() == 7);
  CHECK(workspace.CheckTrash() == 0);
  const auto things = workspace.InTrash();
  REQUIRE(things.size() == 1);
  CHECK(things[0].leaves == bin.On(7));
  const auto rows = mandua::TrashRows(things, mandua::Now());
  CHECK(rows.back().when == "7 days left");
  CHECK(mandua::AboutTrashed(rows.back())
            .back()
            .starts_with("Will be erased on "));
  CHECK(workspace.TrashNotice().starts_with(
      "1 thing will be erased, not before "));
  workspace.SetTrashDays(std::nullopt);
  CHECK(workspace.TrashNotice().empty());
  CHECK_FALSE(workspace.InTrash()[0].leaves);
}

TEST_CASE("an open app checks the trash by itself") {
  const Bin bin;
  SetTrashDays(bin.Root(), 7);
  {
    mandua::DailyTrashCheck daily(bin.Root());
    daily.Tick();
  }
  CHECK(TrashMarks(bin.Root()).size() == 1);
}

TEST_CASE("periods have names") {
  CHECK(mandua::UsualTrashDays().size() == 5);
  CHECK(mandua::TrashDaysName(std::nullopt) == "Only when I say so");
  CHECK(mandua::TrashDaysName(30) == "After 30 days");
  CHECK(mandua::TrashDaysName(365) == "After a year");
  CHECK(mandua::AboutTrashDays(std::nullopt) ==
        "Nothing in the trash is erased by itself.");
}
