#include "mandua/reminders.h"

#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mandua/workspace.h"

#include "test_directory.h"

namespace {

using mandua::DayTime;
using mandua::Instant;
using mandua::InstantOf;
using mandua::ReadDay;
using mandua::ReminderCheck;
using mandua::Reminders;
using mandua::Workspace;
using std::chrono::hours;
using std::chrono::minutes;

struct Fixture {
  explicit Fixture(const std::string& contents) {
    workspace.Create("Plan");
    Write(contents);
    // The first time only says since when.
    CHECK(reminders.Check(At(0)).show.empty());
  }
  void Write(const std::string& contents) {
    workspace.Save("Plan", workspace.Read("Plan").value(), contents);
  }
  static Instant At(int hour, int minute = 0, int day = 0) {
    return InstantOf(mandua::AddDays(*ReadDay("2026-12-29"), day),
                     DayTime(hour * 60 + minute));
  }
  // What is told at a time, as one text.
  std::string Tell(Instant now) {
    check = reminders.Check(now);
    std::string all;
    for (const auto& one : check.show) {
      if (!all.empty()) all += " | ";
      all += one.title + ": " + one.body;
      tag = one.tag;
    }
    return all;
  }

  TemporaryDirectory directory;
  Workspace workspace{directory.Path()};
  Reminders reminders{workspace};
  ReminderCheck check;
  std::string tag;
};

const char kRent[] = "- [ ] Pay rent due:2026-12-29 at:21:00\n";

}  // namespace

TEST_CASE("reminders: each is told once, at its time") {
  Fixture fixture(std::string(kRent) + "- [ ] Someday due:2026-12-29\n");
  CHECK(fixture.Tell(Fixture::At(20, 59)).empty());
  CHECK(fixture.check.next == Fixture::At(21));
  CHECK(fixture.Tell(Fixture::At(21)) == "Pay rent: Today, 21:00 - Plan");
  CHECK_FALSE(fixture.check.next);
  CHECK(fixture.Tell(Fixture::At(21, 1)).empty());
  CHECK(fixture.check.remove.empty());
  // Neither does another program that starts later.
  Reminders again(fixture.workspace);
  CHECK(again.Check(Fixture::At(21, 2)).show.empty());
  // Its text may be written meanwhile, and it is still the same one.
  fixture.Write("\n- [ ] Pay the rent due:2026-12-29 at:21:00\n");
  CHECK(fixture.Tell(Fixture::At(21, 3)).empty());
  CHECK(fixture.check.remove.empty());
  REQUIRE(fixture.reminders.Find(fixture.tag));
  CHECK(fixture.reminders.Find(fixture.tag)->task.line == 2);
  // Another one at the same minute is told, and one at another time too.
  fixture.Write(
      "- [ ] Pay the rent due:2026-12-29 at:21:00\n"
      "- [ ] Call due:2026-12-29 at:21:00\n");
  CHECK(fixture.Tell(Fixture::At(21, 4)) == "Call: Today, 21:00 - Plan");
  fixture.Write("- [ ] Pay the rent due:2026-12-29 at:21:10\n");
  CHECK(fixture.Tell(Fixture::At(21, 5)).empty());
  CHECK(fixture.check.remove.size() == 2);
  CHECK(fixture.check.next == Fixture::At(21, 10));
  CHECK(fixture.Tell(Fixture::At(21, 10)) ==
        "Pay the rent: Today, 21:10 - Plan");
}

TEST_CASE(
    "reminders: ticking takes it away, and one that repeats comes again") {
  Fixture fixture("- [ ] Water due:2026-12-29 at:08:00 every:day remind:1h\n");
  CHECK(fixture.Tell(Fixture::At(7)) == "Water: Today, 08:00 - Plan");
  CHECK(fixture.reminders.Done(fixture.tag, *ReadDay("2026-12-29")));
  CHECK(fixture.workspace.Read("Plan") ==
        "- [ ] Water due:2026-12-30 at:08:00 remind:1h every:day\n");
  CHECK(fixture.Tell(Fixture::At(7, 1)).empty());
  CHECK(fixture.check.remove == std::vector<std::string>{fixture.tag});
  CHECK(fixture.check.next == Fixture::At(7, 0, 1));
  CHECK(fixture.Tell(Fixture::At(7, 0, 1)) == "Water: Today, 08:00 - Plan");
  // It is not as it was any more.
  fixture.Write("- [ ] Water it due:2026-12-30 at:08:00 remind:1h every:day\n");
  CHECK_FALSE(fixture.reminders.Done(fixture.tag, *ReadDay("2026-12-30")));
  CHECK_FALSE(fixture.reminders.Done("99", *ReadDay("2026-12-30")));
  // The task is ticked elsewhere.
  fixture.Write("- [x] Water it due:2026-12-30 at:08:00 remind:1h\n");
  CHECK(fixture.Tell(Fixture::At(7, 2, 1)).empty());
  CHECK(fixture.check.remove == std::vector<std::string>{fixture.tag});
}

TEST_CASE("reminders: two at the same minute are not taken for each other") {
  const std::string sow = "- [ ] Sow due:2026-12-29 at:21:00\n";
  Fixture fixture(kRent + sow);
  CHECK_FALSE(fixture.Tell(Fixture::At(21)).empty());
  const auto rent = fixture.check.show[0].tag;
  CHECK(fixture.reminders.Done(rent, *ReadDay("2026-12-29")));
  fixture.reminders.Later(fixture.tag, Fixture::At(21));
  CHECK(fixture.Tell(Fixture::At(21, 1)).empty());
  CHECK(fixture.check.remove == std::vector<std::string>{rent});
}

TEST_CASE("reminders: later is in an hour, unless the task changes") {
  Fixture fixture(kRent);
  CHECK_FALSE(fixture.Tell(Fixture::At(21)).empty());
  fixture.reminders.Later(fixture.tag, Fixture::At(21, 5));
  CHECK(fixture.Tell(Fixture::At(21, 5)).empty());
  CHECK(fixture.check.remove.empty());
  CHECK(fixture.check.next == Fixture::At(22, 5));
  CHECK(fixture.Tell(Fixture::At(22, 5)) == "Pay rent: Today, 21:00 - Plan");
  CHECK(fixture.Tell(Fixture::At(22, 6)).empty());
  fixture.reminders.Later(fixture.tag, Fixture::At(22, 10));
  fixture.Write("- [x] Pay rent due:2026-12-29 at:21:00\n");
  CHECK(fixture.Tell(Fixture::At(22, 11)).empty());
  CHECK_FALSE(fixture.check.next);
  fixture.Write(kRent);
  CHECK(fixture.Tell(Fixture::At(23, 15)).empty());
}

TEST_CASE("reminders: what was missed is told together, if it is recent") {
  Fixture fixture(
      "- [ ] Old due:2026-12-29 at:08:00\n- [ ] One due:2026-12-29 at:13:00\n"
      "- [ ] Two due:2026-12-29 at:21:00\n- [ ] Now due:2026-12-30 at:00:30\n");
  CHECK(fixture.Tell(Fixture::At(0, 30, 1)) ==
        "2 tasks are due: One, Two | Now: Today, 00:30 - Plan");
  CHECK(fixture.check.show[0].count == 2);
  CHECK_FALSE(fixture.reminders.Find(fixture.check.show[0].tag));
  CHECK_FALSE(fixture.reminders.Done(fixture.check.show[0].tag,
                                     *ReadDay("2026-12-30")));
  CHECK(fixture.Tell(Fixture::At(0, 31, 1)).empty());
  // That of both goes once none is left.
  const auto both = fixture.check.show;
  fixture.Write("- [ ] Two due:2026-12-29 at:21:00\n");
  CHECK(fixture.Tell(Fixture::At(0, 32, 1)).empty());
  CHECK(fixture.check.remove.size() == 1);
  fixture.Write("- [x] Two due:2026-12-29 at:21:00\n");
  CHECK(fixture.Tell(Fixture::At(0, 33, 1)).empty());
  CHECK(fixture.check.remove.size() == 1);
}

TEST_CASE("reminders: many at once are one") {
  const std::string at = " due:2026-12-29 at:21:00\n";
  Fixture fixture("- [ ] a" + at + "- [ ] b" + at + "- [ ] c" + at);
  CHECK_FALSE(fixture.Tell(Fixture::At(21)).empty());
  CHECK(fixture.check.show.size() == 3);
  Fixture more("- [ ] a" + at + "- [ ] b" + at + "- [ ] c" + at + "- [ ] d" +
               at);
  CHECK(more.Tell(Fixture::At(21)) == "4 tasks are due: a, b, c...");
}

TEST_CASE("reminders: nothing is told while they are off") {
  Fixture fixture(std::string(kRent) + "- [ ] b due:2026-12-29 at:22:00\n");
  CHECK_FALSE(fixture.Tell(Fixture::At(21)).empty());
  CHECK(fixture.reminders.Stop() == std::vector<std::string>{fixture.tag});
  CHECK(fixture.reminders.Stop().empty());
  CHECK(fixture.Tell(Fixture::At(22, 5)).empty());
  CHECK(fixture.Tell(Fixture::At(22, 6)).empty());
}

TEST_CASE("reminders: notes that cannot be told apart from new ones") {
  // The first time, what is late already is not told.
  TemporaryDirectory directory;
  Workspace workspace(directory.Path());
  workspace.Create("Plan");
  workspace.Save("Plan", workspace.Read("Plan").value(), kRent);
  Reminders reminders(workspace);
  CHECK(reminders.Check(Fixture::At(21, 30)).show.empty());
  // One that comes late from another device is.
  workspace.Save("Plan", kRent,
                 std::string(kRent) + "- [ ] b due:2026-12-29 at:21:31\n");
  CHECK(reminders.Check(Fixture::At(22, 30)).show.size() == 1);
}

TEST_CASE("reminders: a task can remind several times") {
  Fixture fixture(
      "- [ ] Exam due:2026-12-29 at:21:00 every:day remind:0m,1h,3h\n");
  CHECK(fixture.Tell(Fixture::At(17)).empty());
  CHECK(fixture.check.next == Fixture::At(18));
  CHECK(fixture.Tell(Fixture::At(18)) == "Exam: Today, 21:00 - Plan");
  CHECK(fixture.check.next == Fixture::At(20));
  // The next one takes the place of the one before.
  const auto first = fixture.tag;
  CHECK(fixture.Tell(Fixture::At(20)) == "Exam: Today, 21:00 - Plan");
  CHECK(fixture.check.remove == std::vector<std::string>{first});
  CHECK(fixture.Tell(Fixture::At(20, 1)).empty());
  CHECK(fixture.check.remove.empty());
  // Once it is done, nothing is left of that day.
  CHECK(fixture.reminders.Done(fixture.tag, *ReadDay("2026-12-29")));
  CHECK(fixture.Tell(Fixture::At(21)).empty());
  CHECK(fixture.check.remove == std::vector<std::string>{fixture.tag});
  CHECK(fixture.check.next == Fixture::At(18, 0, 1));
}

TEST_CASE("reminders: a task whose reminders were missed is told once") {
  Fixture fixture(
      "- [ ] Exam due:2026-12-29 at:21:00 remind:0m,10m,1h\n"
      "- [ ] Bus due:2026-12-29 at:18:00 remind:0m,1h\n");
  CHECK(fixture.Tell(Fixture::At(21)) ==
        "Bus: Today, 18:00 - Plan | Exam: Today, 21:00 - Plan");
  CHECK(fixture.Tell(Fixture::At(21, 1)).empty());
}
