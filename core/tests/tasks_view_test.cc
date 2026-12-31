#include "mandua/tasks_view.h"

#include <chrono>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/recent_notes.h"
#include "mandua/workspace.h"

#include "test_directory.h"

namespace {

using mandua::DayTime;
using mandua::Due;
using mandua::Moment;
using mandua::ReadDay;
using mandua::TaskRow;
using mandua::TasksView;
using mandua::Workspace;

using mandua::TaskScope;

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
        case TaskRow::Kind::kHeading:
          text += "# " + row.title + (row.when.empty() ? "" : ", " + row.when);
          break;
        case TaskRow::Kind::kFold:
          text += (row.open ? "v " : "> ") + row.title + " " + row.when;
          break;
        case TaskRow::Kind::kRemark:
          text += "(" + row.title + ")";
          break;
        case TaskRow::Kind::kMore:
          text += "+ " + row.title;
          break;
        case TaskRow::Kind::kFind:
          text += "? " + row.title;
          break;
        case TaskRow::Kind::kContinue:
        case TaskRow::Kind::kNote:
          text += (row.kind == TaskRow::Kind::kNote ? "* " : "= ") + row.title +
                  "|" + row.when + "|" + row.note;
          break;
        case TaskRow::Kind::kTask:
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
  TasksView view{workspace};
};

}  // namespace

TEST_CASE("today: tasks are shown by date, with those of the week folded") {
  Fixture f;
  CHECK(f.Shown() ==
        "# Overdue\n- Fix the drip line|27 Dec|Home!\n# Today\n"
        "- Pay rent|21:00|Home\n> Next 7 days 1\n");
  CHECK(f.view.Rows()[0].overdue);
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
  f.view.Add("Buy milk", kNow);
  CHECK(f.workspace.Read("Tasks") ==
        "# Tasks\n\n- [ ] Buy milk due:2026-12-29\n");
  CHECK(f.Shown().find("- Buy milk||Inbox\n") != std::string::npos);
  f.view.Add("Buy milk", kNow);
  REQUIRE(f.view.Undo(kNow));
  CHECK(f.workspace.Read("Tasks") ==
        "# Tasks\n\n- [ ] Buy milk due:2026-12-29\n");
  REQUIRE(f.view.Undo(kNow));
  CHECK(f.workspace.Read("Tasks") == "# Tasks\n\n");
  CHECK_THROWS(f.view.Add(" ", kNow));
}

TEST_CASE("today: midnight changes what is due") {
  Fixture f;
  f.view.Refresh({*ReadDay("2027-01-01"), DayTime(1)});
  CHECK(f.Shown() ==
        "# Overdue\n- Fix the drip line|27 Dec|Home!\n- Pay rent|29 Dec, "
        "21:00|Home!\n# Today\n- Call Ana||Home\n");
}

TEST_CASE("tasks: a list has every checkbox, a note only those with a date") {
  Fixture f;
  f.workspace.Save("Tasks/House", "",
                   "# House\n\n## Soon\n\n- [ ] Buy a shelf\n"
                   "- [ ] Paint due:2026-12-30\n  Two coats.\n"
                   "  - [ ] Buy a brush\n  - [ ] Call due:2026-12-29\n"
                   "- [x] Old\n");
  f.workspace.Create("Tasks/Empty");
  f.workspace.Save("Tasks", "", "- [ ] Read\n");
  f.view.Show({TaskScope::Kind::kNote, "Tasks/House"}, kNow);
  CHECK(f.view.Title() == "House");
  CHECK(f.Shown() == "- Buy a shelf||\n- Paint|Tomorrow|\n- Call|Today|\n");
  std::string entries;
  for (const auto& one : f.view.Entries()) {
    entries += one.name + " " + std::to_string(one.count) + "\n";
  }
  CHECK(entries == "Today 3\nUpcoming 2\nInbox 1\nEmpty 0\nHouse 3\nHome 3\n");
  // Neither is in the tree of notes, but both can be found.
  CHECK(f.workspace.Tree() == std::vector<std::string>{"house/Home"});
  CHECK(f.workspace.Notes("shelf") == std::vector<std::string>{"Tasks/House"});

  f.view.Show({TaskScope::Kind::kNote, "house/Home"}, kNow);
  CHECK(f.Shown() ==
        "- Pay rent|Today, 21:00|\n- Fix the drip line|Overdue 27 Dec|!\n"
        "- Call Ana|Fri 1 Jan|\n");
  f.view.Show({TaskScope::Kind::kNote, "Tasks/Empty"}, kNow);
  CHECK(f.Shown() == "(Nothing to do here)\n");
  // Somebody else threw it away.
  f.workspace.Trash("Tasks/Empty");
  f.view.Refresh(kNow);
  CHECK(f.view.Scope() == TaskScope{});
}

TEST_CASE("tasks: one without a date is ticked, dated and undone in its list") {
  Fixture f;
  const std::string list = "- [ ] Read\n- [ ] Rest due:2026-12-29 every:day\n";
  f.workspace.Save("Tasks", "", list);
  const auto read = [&] {
    return f.workspace.Read("Tasks").value();
  };
  f.view.Show({TaskScope::Kind::kNote, "Tasks"}, kNow);
  REQUIRE(f.view.Tick(0, kNow));
  REQUIRE(f.view.Tick(1, kNow));
  CHECK(f.Shown() == "x Read||\nx Rest|→ Tomorrow|\n");
  REQUIRE(f.view.Undo(kNow));
  REQUIRE(f.view.Undo(kNow));
  CHECK(read() == list);
  REQUIRE(f.view.Move(0, Due{*ReadDay("2026-12-29")}, kNow));
  CHECK(f.view.Count() == 4);
  REQUIRE(f.view.Move(0, std::nullopt, kNow));
  CHECK(read() == list);
  CHECK(f.Shown() == "- Read||\n- Rest|Today|\n");
}

TEST_CASE("tasks: what is added goes to what is shown") {
  Fixture f;
  f.workspace.Create("Tasks/House");
  const auto add = [&](const TaskScope& scope, const std::string& text) {
    f.view.Show(scope, kNow);
    const auto id = f.view.Add(text, kNow);
    const auto all = f.workspace.Read(id).value();
    const auto line = all.substr(0, all.size() - 1);
    return id + ": " + line.substr(line.rfind('\n') + 1);
  };
  using Kind = TaskScope::Kind;
  CHECK(add({Kind::kHome}, "One") == "Tasks: - [ ] One");
  CHECK(add({Kind::kToday}, "Two") == "Tasks: - [ ] Two due:2026-12-29");
  CHECK(add({Kind::kUpcoming}, "Six friday 9pm") ==
        "Tasks: - [ ] Six due:2027-01-01 at:21:00");
  CHECK(add({Kind::kNote, "Tasks/House"}, "Three") ==
        "Tasks/House: - [ ] Three");
  CHECK(add({Kind::kNote, "house/Home"}, "Four") ==
        "house/Home: - [ ] Four due:2026-12-29");
}

TEST_CASE("tasks: one goes to another list with what is below it") {
  Fixture f;
  const std::string from =
      "# Tasks\r\n\r\n- [ ] Paint\r\n  Two coats.\r\n\r\n  - [x] Brush\r\n"
      "- [ ] Rest\r\n";
  f.workspace.Save("Tasks", "", from);
  f.view.Show({TaskScope::Kind::kNote, "Tasks"}, kNow);
  REQUIRE(f.view.CanFile(0));
  REQUIRE(f.view.File(0, "Tasks/House", kNow));
  CHECK(f.workspace.Read("Tasks") == "# Tasks\r\n\r\n- [ ] Rest\r\n");
  CHECK(f.workspace.Read("Tasks/House") ==
        "# House\n\n- [ ] Paint\n  Two coats.\n\n  - [x] Brush\n");
  REQUIRE(f.view.Undo(kNow));
  CHECK(f.workspace.Read("Tasks") == from);
  CHECK(f.workspace.Read("Tasks/House") == "# House\n\n");
  // Not over what somebody else wrote meanwhile.
  REQUIRE(f.view.File(0, "Tasks/House", kNow));
  f.workspace.Save("Tasks/House", *f.workspace.Read("Tasks/House"), "Mine\n");
  CHECK_FALSE(f.view.Undo(kNow));
  CHECK(f.workspace.Read("Tasks/House") == "Mine\n");
  CHECK(f.workspace.Read("Tasks") == "# Tasks\r\n\r\n- [ ] Rest\r\n");
  // It stays where it is if it is there already, and nothing goes twice.
  REQUIRE(f.view.File(0, "Tasks", kNow));
  f.workspace.Save("Tasks", *f.workspace.Read("Tasks"), "- [ ] Other\n");
  CHECK_FALSE(f.view.File(0, "Tasks/House", kNow));
  CHECK(f.workspace.Read("Tasks/House") == "Mine\n");

  f.view.Show({TaskScope::Kind::kNote, "house/Home"}, kNow);
  CHECK_FALSE(f.view.CanFile(0));
  CHECK_FALSE(f.view.File(0, "Tasks", kNow));
}

TEST_CASE("tasks: one is deleted with what is below it, and comes back") {
  Fixture f;
  const std::string from =
      "# Tasks\n\n- [ ] Paint\n  Two coats.\n\n  - [x] Brush\n- [ ] Rest\n";
  f.workspace.Save("Tasks", "", from);
  f.view.Show({TaskScope::Kind::kNote, "Tasks"}, kNow);
  REQUIRE(f.view.Delete(0, kNow));
  CHECK(f.workspace.Read("Tasks") == "# Tasks\n\n- [ ] Rest\n");
  REQUIRE(f.view.Undo(kNow));
  CHECK(f.workspace.Read("Tasks") == from);
  // What was written meanwhile stays, and the task is not lost.
  REQUIRE(f.view.Delete(0, kNow));
  f.workspace.Save("Tasks", *f.workspace.Read("Tasks"), "- [ ] Other\n");
  REQUIRE(f.view.Undo(kNow));
  CHECK(f.workspace.Read("Tasks") ==
        "- [ ] Other\n- [ ] Paint\n  Two coats.\n\n  - [x] Brush\n");
  // Nothing is deleted instead of one that is gone.
  f.workspace.Save("Tasks", *f.workspace.Read("Tasks"), "- [ ] New\n");
  CHECK_FALSE(f.view.Delete(0, kNow));
  CHECK(f.workspace.Read("Tasks") == "- [ ] New\n");
}

TEST_CASE("tasks: one that goes out of sight says where it is") {
  Fixture f;
  f.view.Show({TaskScope::Kind::kToday}, kNow);
  f.view.Add("Sweep", kNow);
  CHECK(f.view.Whereabouts(kNow).empty());
  f.view.Add("Rent tomorrow", kNow);
  CHECK(f.view.Whereabouts(kNow) == "Inbox · Tomorrow");
  f.view.Show({TaskScope::Kind::kHome}, kNow);
  f.view.AddToInbox("Shelf", kNow);
  CHECK(f.view.Whereabouts(kNow) == "Inbox");
}

TEST_CASE("tasks: what comes later is by day and then by month") {
  Fixture f(
      "- [ ] A due:2026-12-30 at:09:00\n- [ ] B due:2027-01-12\n"
      "- [ ] C due:2027-01-20\n- [ ] D due:2027-01-31\n"
      "- [ ] E due:2028-01-01\n- [ ] F due:2026-12-29\n");
  f.view.Show({TaskScope::Kind::kUpcoming}, kNow);
  CHECK(f.Shown() ==
        "# Tomorrow\n- A|09:00|Home\n# Tue 12 Jan\n- B||Home\n"
        "# January 2027\n- C|Wed 20 Jan|Home\n- D|Sun 31 Jan|Home\n"
        "# January 2028\n- E|Sat 1 Jan 2028|Home\n");
  f.Write("");
  f.view.Refresh(kNow);
  CHECK(f.Shown() == "(Nothing is due later)\n");
}

TEST_CASE("tasks: an open one is changed part by part, and undone") {
  Fixture f;
  const std::string list =
      "- [ ] Paint due:2026-12-29\n  Blue\n  - [x] Buy\n  - [ ] Sand\n"
      "- [ ] Rest\n";
  f.workspace.Save("Tasks", "", list);
  f.view.Show({TaskScope::Kind::kNote, "Tasks"}, kNow);
  REQUIRE(f.view.Rows().size() == 2);
  CHECK(f.view.Rows()[0].steps == "1/2");
  CHECK(f.view.Rows()[1].steps.empty());
  auto open = f.view.Open(0);
  REQUIRE(open);
  using Kind = mandua::DetailChange::Kind;
  using Came = mandua::DetailOutcome::Kind;
  {
    auto came = f.view.Change("Tasks", *open, {Kind::kTick, "", 1}, kNow);
    REQUIRE(came.kind == mandua::DetailOutcome::Kind::kWritten);
    open = came.task;
  }
  CHECK(open->steps[1].done);
  CHECK(f.view.Rows()[0].steps == "2/2");
  // Lines before it do not matter.
  f.workspace.Save("Tasks", f.workspace.Read("Tasks").value(),
                   "New\n\n" + f.workspace.Read("Tasks").value());
  {
    auto came = f.view.Change("Tasks", *open, {Kind::kText, "Paint it"}, kNow);
    REQUIRE(came.kind == mandua::DetailOutcome::Kind::kWritten);
    open = came.task;
  }
  CHECK(open->line == 3);
  CHECK(f.view.RowOf("Tasks", *open) == 0);
  CHECK(f.view.Rows()[0].title == "Paint it");
  REQUIRE(f.view.Undo(kNow));
  CHECK(f.view.Rows()[0].title == "Paint");
  // Another device wrote in another part, and both stay.
  const auto write = [&](const std::string& from, const std::string& to) {
    const auto before = f.workspace.Read("Tasks").value();
    auto after = before;
    after.replace(after.find(from), from.size(), to);
    f.workspace.Save("Tasks", before, after);
  };
  open = f.view.Open(0);
  REQUIRE(open);
  write("[x] Sand", "[ ] Sand it");
  auto came = f.view.Change("Tasks", *open, {Kind::kNote, "Red"}, kNow);
  REQUIRE(came.kind == Came::kWritten);
  CHECK(came.task.note == "Red");
  CHECK(came.task.steps[1].text == "Sand it");
  // In the same one, nothing is written until somebody chooses.
  open = came.task;
  write("Red", "Green");
  const auto now = f.workspace.Read("Tasks").value();
  came = f.view.Change("Tasks", *open, {Kind::kNote, "Blue"}, kNow);
  CHECK(came.kind == Came::kConflict);
  CHECK(came.other == "Green");
  CHECK(f.workspace.Read("Tasks") == now);
  came = f.view.Change("Tasks", came.task, came.change, kNow);
  CHECK(came.kind == Came::kWritten);
  CHECK(came.task.note == "Blue");
  // A step that is gone would be written again.
  open = came.task;
  write("  - [x] Buy\n", "");
  came = f.view.Change("Tasks", *open, {Kind::kStep, "Buy it", 0}, kNow);
  CHECK(came.kind == Came::kConflict);
  // Even with another date it is the same task.
  write("due:2026-12-29", "due:2026-12-30");
  REQUIRE(f.view.Again("Tasks", *open));
  CHECK(f.view.Again("Tasks", *open)->steps.size() == 1);
  f.workspace.Save("Tasks", f.workspace.Read("Tasks").value(), "- [ ] Rest\n");
  CHECK_FALSE(f.view.Again("Tasks", *open));
  came = f.view.Change("Tasks", *open, {Kind::kText, "Mine"}, kNow);
  CHECK(came.kind == Came::kGone);
  CHECK(f.workspace.Read("Tasks") == "- [ ] Rest\n");
}

TEST_CASE("tasks: one that was just ticked can be opened and changed") {
  Fixture f;
  f.workspace.Save("Tasks", "",
                   "- [ ] Read\n  Slowly\n"
                   "- [ ] Rest due:2026-12-29 every:day\n");
  f.view.Show({TaskScope::Kind::kNote, "Tasks"}, kNow);
  REQUIRE(f.view.Tick(0, kNow));
  auto open = f.view.Open(0);
  REQUIRE(open);
  CHECK(open->note == "Slowly");
  {
    auto came = f.view.Change(
        "Tasks", *open, {mandua::DetailChange::Kind::kText, "Read it"}, kNow);
    REQUIRE(came.kind == mandua::DetailOutcome::Kind::kWritten);
    open = came.task;
  }
  CHECK(f.Shown() == "x Read it||\n- Rest|Today|\n");
  REQUIRE(f.view.Tick(1, kNow));
  open = f.view.Open(1);
  REQUIRE(open);
  CHECK(open->text == "Rest");
}

TEST_CASE("home: a glimpse of the tasks and the notes") {
  Fixture f("");
  f.view.Show({TaskScope::Kind::kHome}, kNow);
  CHECK(f.Shown() ==
        "# Today, Tuesday 29 December\n(Nothing is due today)\n"
        "# Recent notes\n* Home|Now|house\n? Open another note...\n");
  // With only the one to go on with, there is no other.
  mandua::RememberNote(f.directory.Path(), "house/Home");
  f.view.Refresh(kNow);
  CHECK(f.Shown().ends_with("(Nothing is due today)\n"));
  std::string many;
  for (int i = 0; i < 5; ++i)
    many += "- [ ] Old due:2026-12-0" + std::to_string(i + 1) + "\n";
  for (int i = 0; i < 9; ++i) many += "- [ ] Now due:2026-12-29\n";
  for (int i = 0; i < 5; ++i)
    many += "- [ ] Next due:2027-06-0" + std::to_string(i + 1) + "\n";
  f.Write(many);
  f.workspace.Create("Tasks/House");
  for (int i = 0; i < 12; ++i) f.workspace.Create("n" + std::to_string(i));
  mandua::RememberNote(f.directory.Path(), "house/Home");
  mandua::RememberNote(f.directory.Path(), "Tasks/House");
  mandua::RememberNote(f.directory.Path(), "gone");
  f.view.Refresh(kNow);
  const auto shown = f.Shown();
  CHECK(shown.starts_with(
      "= Home||house\n# Today, Tuesday 29 December\n- Old|1 Dec|Home!\n"));
  const auto count = [&](const std::string& part) {
    std::size_t found = 0;
    for (auto at = shown.find(part); at != std::string::npos;
         at = shown.find(part, at + 1)) {
      ++found;
    }
    return found;
  };
  CHECK(count("- Old") == 3);
  CHECK(count("- Now") == 5);
  CHECK(count("+ 6 more\n# Coming up\n") == 1);
  CHECK(count("- Next") == 3);
  CHECK(count("* ") == 8);
  CHECK(count("* House") == 0);
}

TEST_CASE("home: how long ago is told in few letters") {
  using std::chrono::hours;
  using std::chrono::minutes;
  const auto ago = [](std::chrono::seconds time) {
    return mandua::AgeLabel(time, kNow);
  };
  CHECK(ago(hours(-3)) == "Now");
  CHECK(ago(minutes(1)) == "1 min");
  CHECK(ago(minutes(59)) == "59 min");
  // It is ten in the morning.
  CHECK(ago(hours(10)) == "10 h");
  CHECK(ago(minutes(601)) == "Yesterday");
  CHECK(ago(hours(34)) == "Yesterday");
  CHECK(ago(minutes(34 * 60 + 1)) == "Sun");
  CHECK(ago(hours(24 * 6)) == "Wed");
  CHECK(ago(hours(24 * 7)) == "22 Dec");
  CHECK(ago(hours(24 * 365)) == "29 Dec 2025");
}
