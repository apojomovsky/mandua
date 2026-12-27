#include "mandua/today.h"

#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mandua/workspace.h"

#include "test_directory.h"

namespace {

using mandua::DayTime;
using mandua::Due;
using mandua::Moment;
using mandua::ReadDay;
using mandua::TodayRow;
using mandua::TodayView;
using mandua::Workspace;

// A Tuesday.
const Moment kNow{*ReadDay("2026-12-29"), DayTime(10 * 60)};

const char kHome[] =
    "# Home\n\n- [ ] Pay rent due:2026-12-29 at:21:00\n"
    "- [ ] Fix the drip line due:2026-12-27\n- [ ] Someday\n"
    "- [ ] Call Ana due:2027-01-01\n- [x] Old due:2026-12-01\n";

struct Fixture {
  explicit Fixture(const std::string& contents = kHome) {
    workspace.Create("house/Home");
    Write(contents);
    view.Refresh(kNow);
  }

  void Write(const std::string& contents) {
    workspace.Save("house/Home", Home(), contents);
  }

  std::string Home() { return workspace.Read("house/Home").value(); }

  std::string Shown() const {
    std::string text;
    for (const auto& row : view.Rows()) {
      switch (row.kind) {
        case TodayRow::Kind::kHeading:
          text += "# " + row.title;
          break;
        case TodayRow::Kind::kFold:
          text += (row.open ? "v " : "> ") + row.title + " " + row.when;
          break;
        case TodayRow::Kind::kRemark:
          text += "(" + row.title + ")";
          break;
        case TodayRow::Kind::kTask:
          text += std::string(row.task.task.done ? "x " : "- ") + row.title +
                  "|" + row.when + "|" + row.note + (row.overdue ? "!" : "");
      }
      text += "\n";
    }
    return text;
  }

  std::size_t Row(const std::string& title) const {
    std::size_t at = 0;
    while (view.Rows().at(at).title != title) ++at;
    return at;
  }

  TemporaryDirectory directory;
  Workspace workspace{directory.Path()};
  TodayView view{workspace};
};

}  // namespace

TEST_CASE("today: tasks are shown by date, with those of the week folded") {
  Fixture f;
  CHECK(f.Shown() ==
        "# Overdue\n- Fix the drip line|27 Dec|Home!\n# Today\n"
        "- Pay rent|21:00|Home\n> Next 7 days 1\n");
  CHECK(f.view.Count() == 2);
  f.view.Fold(kNow);
  CHECK(f.Shown().ends_with("v Next 7 days 1\n- Call Ana|Fri 1 Jan|Home\n"));
  f.view.Leave();
  f.view.Refresh(kNow);
  CHECK(f.Shown().ends_with("> Next 7 days 1\n"));
}

TEST_CASE("today: having nothing to do is said") {
  Fixture f("# Home\n\n- [ ] Someday\n");
  CHECK(f.Shown() == "# Today\n(Nothing is due today)\n");
  CHECK(f.view.Count() == 0);
  CHECK_FALSE(f.view.Tick(0, kNow));
  CHECK_FALSE(f.view.Tick(9, kNow));
  CHECK_FALSE(f.view.Undo(kNow));
}

TEST_CASE("today: what is ticked stays in sight until leaving") {
  Fixture f;
  REQUIRE(f.view.Tick(f.Row("Pay rent"), kNow));
  CHECK(f.Home().find("- [x] Pay rent due:2026-12-29") != std::string::npos);
  CHECK(f.Shown().find("x Pay rent|21:00|Home\n") != std::string::npos);
  CHECK(f.view.Count() == 1);
  // It can be unticked there, and undone.
  REQUIRE(f.view.Tick(f.Row("Pay rent"), kNow));
  CHECK(f.Home() == kHome);
  CHECK(f.Shown().find("- Pay rent|21:00|Home\n") != std::string::npos);
  REQUIRE(f.view.Undo(kNow));
  CHECK(f.Home().find("- [x] Pay rent") != std::string::npos);
  REQUIRE(f.view.Undo(kNow));
  CHECK(f.Home() == kHome);
  CHECK(f.Shown().find("\nx ") == std::string::npos);
  CHECK_FALSE(f.view.Undo(kNow));
  REQUIRE(f.view.Tick(f.Row("Fix the drip line"), kNow));
  // A done one is not late.
  CHECK(f.Shown().starts_with("# Overdue\nx Fix the drip line|27 Dec|Home\n"));
  f.view.Leave();
  f.view.Refresh(kNow);
  CHECK(f.Shown().starts_with("# Today\n"));
}

TEST_CASE("today: one that repeats goes to its next date, in sight") {
  const std::string home = "- [ ] Rent due:2026-12-29 every:month\n";
  const std::string after = "- [ ] Rent due:2027-01-29 every:month\n";
  Fixture f(home);
  REQUIRE(f.view.Tick(1, kNow));
  CHECK(f.Home() == after);
  CHECK(f.Shown() == "# Today\nx Rent|→ Fri 29 Jan|Home\n");
  CHECK(f.view.Count() == 0);
  // Ticking it again brings it back, once.
  REQUIRE(f.view.Tick(1, kNow));
  CHECK(f.Home() == home);
  CHECK(f.Shown() == "# Today\n- Rent||Home\n");
  CHECK_FALSE(f.view.Undo(kNow));

  REQUIRE(f.view.Tick(1, kNow));
  REQUIRE(f.view.Undo(kNow));
  CHECK(f.Home() == home);
  CHECK(f.Shown() == "# Today\n- Rent||Home\n");

  // Moving it then is about the next one.
  REQUIRE(f.view.Tick(1, kNow));
  REQUIRE(f.view.Move(1, Due{*ReadDay("2026-12-29")}, kNow));
  CHECK(f.Home() == home);
  CHECK(f.Shown() == "# Today\n- Rent||Home\n");

  // Another device changed it meanwhile.
  REQUIRE(f.view.Tick(1, kNow));
  f.Write("- [ ] Rent due:2027-01-30\n");
  CHECK_FALSE(f.view.Tick(1, kNow));
  CHECK(f.Home() == "- [ ] Rent due:2027-01-30\n");
  REQUIRE(f.view.Tick(0, kNow) == false);
}

TEST_CASE("today: a daily one is in sight twice, today and tomorrow") {
  Fixture f("- [ ] Water due:2026-12-28 at:09:00 every:day\n");
  REQUIRE(f.view.Tick(1, kNow));
  // It was late, so it is for today now.
  CHECK(f.Home() == "- [ ] Water due:2026-12-29 at:09:00 every:day\n");
  CHECK(f.view.Count() == 1);
  REQUIRE(f.view.Tick(f.view.Rows().size() - 1, kNow));
  CHECK(f.Home() == "- [ ] Water due:2026-12-30 at:09:00 every:day\n");
  CHECK(f.view.Count() == 0);
  REQUIRE(f.view.Undo(kNow));
  REQUIRE(f.view.Undo(kNow));
  CHECK(f.Home() == "- [ ] Water due:2026-12-28 at:09:00 every:day\n");
  CHECK(f.Shown() ==
        "# Overdue\n- Water|28 Dec, 09:00|Home!\n# Today\n"
        "(Nothing is due today)\n");
}

TEST_CASE("today: a task is moved, and moved back") {
  Fixture f;
  REQUIRE(f.view.Move(f.Row("Fix the drip line"), Due{*ReadDay("2026-12-30")},
                      kNow));
  CHECK(f.Home().find("drip line due:2026-12-30\n") != std::string::npos);
  CHECK(f.Shown().find("> Next 7 days 2") != std::string::npos);
  REQUIRE(f.view.Move(f.Row("Pay rent"), std::nullopt, kNow));
  CHECK(f.Home().find("- [ ] Pay rent\n") != std::string::npos);
  CHECK(f.view.Count() == 0);
  // The note may have changed meanwhile.
  f.Write("New\n" + f.Home());
  REQUIRE(f.view.Undo(kNow));
  REQUIRE(f.view.Undo(kNow));
  CHECK(f.Home() == std::string("New\n") + kHome);
}

TEST_CASE("today: nothing is written if the line is not there any more") {
  Fixture f;
  const auto row = f.Row("Pay rent");
  const std::string other = "- [ ] Pay the rent due:2026-12-29\n";
  f.Write(other);
  CHECK_FALSE(f.view.Tick(row, kNow));
  CHECK(f.Home() == other);
  CHECK(f.Shown() == "# Today\n- Pay the rent||Home\n");
  REQUIRE(f.view.Tick(1, kNow));
  f.Write("Gone\n");
  CHECK_FALSE(f.view.Undo(kNow));
  CHECK(f.Home() == "Gone\n");
}

TEST_CASE("today: a new task goes to its note, and can be undone") {
  Fixture f;
  f.view.Add("Tasks", "Buy milk", kNow);
  CHECK(f.workspace.Read("Tasks") ==
        "# Tasks\n\n- [ ] Buy milk due:2026-12-29\n");
  CHECK(f.Shown().find("- Buy milk||Tasks\n") != std::string::npos);
  f.view.Add("Tasks", "Buy milk", kNow);
  REQUIRE(f.view.Undo(kNow));
  CHECK(f.workspace.Read("Tasks") ==
        "# Tasks\n\n- [ ] Buy milk due:2026-12-29\n");
  REQUIRE(f.view.Undo(kNow));
  CHECK(f.workspace.Read("Tasks") == "# Tasks\n\n");
  CHECK_THROWS(f.view.Add("Tasks", " ", kNow));
}

TEST_CASE("today: midnight changes what is due") {
  Fixture f;
  f.view.Refresh({*ReadDay("2027-01-01"), DayTime(1)});
  CHECK(f.Shown() ==
        "# Overdue\n- Fix the drip line|27 Dec|Home!\n- Pay rent|29 Dec, "
        "21:00|Home!\n# Today\n- Call Ana||Home\n");
}
