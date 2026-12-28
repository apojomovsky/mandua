#include "mandua/trash_view.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/language.h"
#include "mandua/workspace.h"

#include "test_directory.h"

namespace {

using Kind = mandua::TrashRow::Kind;
using std::chrono::year;

mandua::Trashed Thing(const std::string& path, const mandua::Moment& when,
                      bool folder = false) {
  return {"id " + path, path, folder, false,
          mandua::InstantOf(when.day, when.time)};
}

std::vector<std::string> Titles(const std::vector<mandua::TrashRow>& rows) {
  std::vector<std::string> titles;
  for (const auto& row : rows) {
    titles.push_back(row.kind == Kind::kHeading
                         ? "[" + row.title + "]"
                         : row.title + "|" + row.place + "|" + row.when);
  }
  return titles;
}

using Strings = std::vector<std::string>;

}  // namespace

TEST_CASE("the trash is arranged by when things were deleted") {
  const mandua::Moment now{year(2027) / 1 / 13, std::chrono::hours(15)};
  const auto at = [&](int days, int hour) {
    return mandua::Moment{mandua::AddDays(now.day, -days),
                          std::chrono::hours(hour)};
  };
  std::vector<mandua::Trashed> things = {
      Thing("Boiler.md", at(0, 14)),      Thing("a/Old trips", at(0, 9), true),
      Thing("a/b/Balcony.md", at(1, 9)),  Thing("Tasks/House.md", at(6, 9)),
      Thing("assets/rail.jpg", at(7, 9)), Thing("scan.pdf", at(40, 9))};
  things.push_back({"old", "v1.2.md", false, false, std::nullopt});
  const auto rows = TrashRows(things, now);
  CHECK(Titles(rows) == Strings{"[Today]", "Boiler||14:00", "Old trips|a|09:00",
                                "[Last 7 days]", "Balcony|a/b|Tue",
                                "House||Thu", "[Before that]",
                                "rail.jpg|assets|6 Jan", "scan.pdf||4 Dec 2026",
                                "[Before this version]", "v1.2||"});
  CHECK(rows[1].kind == Kind::kNote);
  CHECK(rows[2].kind == Kind::kFolder);
  CHECK(rows[5].kind == Kind::kList);
  CHECK(rows[7].kind == Kind::kPicture);
  CHECK(rows[8].kind == Kind::kFile);
  CHECK(rows[1].thing.id == "id Boiler.md");

  CHECK(Titles(TrashRows(things, now, "TRIP")) ==
        Strings{"[Today]", "Old trips|a|09:00"});
  CHECK(Titles(TrashRows(things, now, "a/b")) ==
        Strings{"[Last 7 days]", "Balcony|a/b|Tue"});
  CHECK(TrashRows(things, now, "nothing").empty());
  // A clock that went back does not lose anything.
  CHECK(Titles(TrashRows({Thing("x.md", at(-3, 9))}, now)).front() ==
        "[Today]");
}

TEST_CASE("what was deleted can be read, wherever it was") {
  TemporaryDirectory temporary;
  const auto& root = temporary.Path();
  mandua::Workspace workspace(root);
  workspace.Create("work/Plan");
  workspace.Create("work/old/Ideas");
  std::ofstream(root / "work/data.bin", std::ios::binary) << "12345";
  std::ofstream(root / "raw.md", std::ios::binary) << "\xff\xfe";
  workspace.Trash("raw");
  workspace.TrashFolder("work");
  workspace.Create("Notes");
  workspace.Trash("Notes");
  const auto rows = TrashRows(workspace.InTrash(), mandua::Now());
  REQUIRE(rows.size() == 4);
  CHECK(ReadTrashed(root, rows[1]) == "# Notes\n\n");
  const auto folder = ReadTrashed(root, rows[2]);
  CHECK(folder.find("- data.bin") != std::string::npos);
  CHECK(folder.find("- old/Ideas") != std::string::npos);
  CHECK(folder.find("- Plan") != std::string::npos);
  CHECK(ReadTrashed(root, rows[3]).find('\xff') == std::string::npos);
  CHECK(std::filesystem::exists(PathInTrash(root, rows[2].thing) / "Plan.md"));

  // It is gone meanwhile.
  workspace.EraseTrashed(rows[1].thing.id);
  CHECK(ReadTrashed(root, rows[1]) == "It is no longer in the trash");
}

TEST_CASE("the trash tells where something was and since when") {
  mandua::TrashRow row;
  row.kind = Kind::kNote;
  row.place = "Projects/2027";
  row.thing = Thing("Projects/2027/a.md",
                    {year(2026) / 12 / 26, std::chrono::hours(18)});
  CHECK(AboutTrashed(row) ==
        Strings{"Was in Projects/2027", "Deleted on Sat 26 Dec 2026, 18:00"});
  row.place.clear();
  row.thing.elsewhere = true;
  CHECK(
      AboutTrashed(row) ==
      Strings{"Was in no folder",
              "Deleted on another device, arrived on Sat 26 Dec 2026, 18:00"});
  row.kind = Kind::kList;
  row.thing.elsewhere = false;
  row.thing.deleted.reset();
  CHECK(AboutTrashed(row) == Strings{"List of tasks"});
  CHECK(mandua::ThingCount(1) == "1 thing");
  CHECK(mandua::ThingCount(2) == "2 things");
}
