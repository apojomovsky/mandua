#include "mandua/tasks.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mandua/live_view.h"
#include "mandua/tasks_view.h"
#include "mandua/workspace.h"

#include "test_directory.h"

namespace {

using mandua::AddTask;
using mandua::ChangeTask;
using mandua::DayTime;
using mandua::Due;
using mandua::DueTask;
using mandua::FindTypedDue;
using mandua::MakeAgenda;
using mandua::Moment;
using mandua::ReadDay;
using mandua::SetDue;
using mandua::TaskChange;
using mandua::TasksIn;
using mandua::markdown::TextEdit;
using mandua::markdown::ViewLive;

// A Tuesday.
const Moment kNow{*ReadDay("2026-12-29"), DayTime(10 * 60)};
const Due kFriday{*ReadDay("2027-01-01")};
const Due kFridayNight{*ReadDay("2027-01-01"), DayTime(21 * 60)};

std::string Applied(std::string source, const TextEdit& edit) {
  return source.replace(edit.begin, edit.end - edit.begin, edit.text);
}

// The note with the selection or cursor marked by `|`, before and after.
std::string Dated(std::string source, const std::optional<Due>& due) {
  const auto begin = source.find('|');
  source.erase(begin, 1);
  auto end = source.find('|');
  if (end == std::string::npos) {
    end = begin;
  } else {
    source.erase(end, 1);
  }
  const auto edit = SetDue(source, begin, end, due);
  if (!edit) return "none";
  auto result = Applied(source, *edit);
  if (edit->selection_end != edit->selection_begin) {
    result.insert(edit->selection_end, "|");
  }
  return result.insert(edit->selection_begin, "|");
}

}  // namespace

TEST_CASE("tasks: those of a note, with their dates") {
  const std::string source =
      "# Home\n\n- [ ] Pay **rent** due:2027-01-01 at:21:00 every:month\n"
      "- [x] at:09:00 Call [[Ana]] due:2026-12-01\n"
      "  1. [ ] Inside\n- plain due:2027-01-01\n"
      "- [ ] `due:2027-01-01` code\n- [ ] Some due:soon\n\n"
      "```\n- [ ] no due:2027-01-01\n```\n";
  const auto tasks = TasksIn(source);
  REQUIRE(tasks.size() == 5);
  CHECK(tasks[0].line == 3);
  CHECK(tasks[0].title == "Pay rent");
  CHECK(tasks[0].due == kFridayNight);
  CHECK(tasks[0].repeat == mandua::ReadRepeat("every:month"));
  CHECK(source.substr(tasks[0].begin).starts_with(tasks[0].source));
  CHECK(tasks[1].done);
  CHECK(tasks[1].title == "Call Ana");
  CHECK(tasks[1].due == Due{*ReadDay("2026-12-01"), DayTime(9 * 60)});
  CHECK(tasks[2].title == "Inside");
  CHECK(tasks[2].line == 5);
  CHECK_FALSE(tasks[3].due);
  CHECK(tasks[4].title == "Some due:soon");
  CHECK_FALSE(tasks[4].due);
  CHECK(TasksIn(source, /*dated=*/true).size() == 2);
  CHECK(TasksIn("- [ ] a\n", /*dated=*/true).empty());
}

TEST_CASE("tasks: setting a date") {
  const std::tuple<const char*, std::optional<Due>, const char*> table[] = {
      {"- [ ] Pay| rent", kFriday, "- [ ] Pay| rent due:2027-01-01"},
      {"- [ ] Pay rent|\nb", kFridayNight,
       "- [ ] Pay rent due:2027-01-01 at:21:00|\nb"},
      // Another date goes where the old one was, and other words stay.
      {"- [ ] A| due:2026-05-05 at:10:00 every:month x", kFriday,
       "- [ ] A| due:2027-01-01 every:month x"},
      {"- [ ] at:10:00 A| due:2026-05-05", kFridayNight,
       "- [ ] A| due:2027-01-01 at:21:00"},
      {"- [ ] A| due:soon", kFriday, "- [ ] A| due:soon due:2027-01-01"},
      {"- [ ] `due:2026-01-01`|", kFriday,
       "- [ ] `due:2026-01-01` due:2027-01-01|"},
      // What is not a task becomes one.
      {"Pay| rent", kFriday, "- [ ] Pay| rent due:2027-01-01"},
      {"  - Pay| rent", kFriday, "  - [ ] Pay| rent due:2027-01-01"},
      {"|", kFriday, "- [ ] | due:2027-01-01"},
      {"- [x] A|", kFriday, "- [x] A due:2027-01-01|"},
      // Several at once.
      {"|- [ ] a\n\nb\n|c", kFriday,
       "|- [ ] a due:2027-01-01\n\n- [ ] b due:2027-01-01|\nc"},
      {"- [ ] a|\r\n- [ ] b\r\n", kFriday,
       "- [ ] a due:2027-01-01|\r\n- [ ] b\r\n"},
      // Taking it away.
      {"- [ ] A| due:2027-01-01 at:21:00 b", std::nullopt, "- [ ] A| b"},
      {"- [ ] due:2027-01-01 A|", std::nullopt, "- [ ] A|"},
      {"- [ ] A|", std::nullopt, "none"},
      {"A|", std::nullopt, "none"},
      {"- [ ] A| due:2027-01-01", kFriday, "none"},
      {"```\na|\n```", kFriday, "none"},
  };
  for (const auto& [source, due, result] : table) {
    CAPTURE(source);
    CHECK(Dated(source, due) == result);
  }
}

TEST_CASE("tasks: a typed date is found and written") {
  const std::string source = "a\n- [ ] Pay rent friday 9pm  \nb\n";
  const auto typed = FindTypedDue(source, ViewLive(source), 5, kNow);
  REQUIRE(typed);
  CHECK(source.substr(typed->begin, typed->end - typed->begin) == "friday 9pm");
  CHECK(typed->due == kFridayNight);
  CHECK(Applied(source, mandua::WriteTypedDue(*typed)) ==
        "a\n- [ ] Pay rent due:2027-01-01 at:21:00  \nb\n");
  for (const auto* other :
       {"Pay rent friday", "- Pay rent friday", "- [x] Pay rent friday",
        "- [ ] Pay rent due:2027-01-01 friday", "- [ ] Pay rent `friday`",
        "- [ ] friday", "- [ ] ", "```\n- [ ] Pay rent friday\n```"}) {
    CAPTURE(other);
    CHECK_FALSE(FindTypedDue(other, ViewLive(other), 5, kNow));
  }
}

TEST_CASE("tasks: only words that were typed become a date") {
  mandua::DateTyping typing;
  const std::string source = "- [ ] Pay rent friday";
  const auto pending = [&typing](const std::string& note) {
    return typing.Pending(note, ViewLive(note), kNow);
  };
  // They were there, or a letter was typed before them.
  CHECK_FALSE(pending(source));
  typing.Type(8);
  CHECK_FALSE(pending(source));
  typing.Type(source.size());
  const auto typed = pending(source);
  REQUIRE(typed);
  CHECK(Applied(source, typing.Convert(source, *typed)) ==
        "- [ ] Pay rent due:2027-01-01");
  CHECK_FALSE(pending(source));
  // Undoing something else changes nothing.
  typing.Undo("- [ ] Pay rent due:2027-01-01");
  // Once they are brought back, they stay.
  typing.Undo("a\n" + source + "\n");
  typing.Type(source.size());
  CHECK_FALSE(pending(source));
  typing.Type(source.size() + 4);
  CHECK_FALSE(pending(source + " 9pm"));
  const std::string other = "- [ ] Call friday";
  typing.Type(other.size());
  CHECK(pending(other));
  // Text before it moves it, and what is pasted after it does not count.
  typing.Follow(0, 0, 2);
  CHECK(pending("a\n" + other));
  typing.Follow(0, 2, 0);
  typing.Follow(other.size(), 0, 9);
  CHECK_FALSE(pending(other + " tomorrow"));
  typing.Follow(other.size() - 1, 10, 0);
  CHECK_FALSE(pending("- [ ] Call frida"));
  typing.Type(other.size());
  CHECK(pending(other));
  typing.Forget();
  CHECK_FALSE(pending(other));
  typing.Type(500);
  CHECK_FALSE(pending(other));
}

TEST_CASE("tasks: changing one that was shown elsewhere") {
  const std::string source =
      "- [ ] a due:2026-12-01\nx\n- [ ] a due:2026-12-01\n  - [ ] b\n";
  const std::string text = "- [ ] a due:2026-12-01";
  const auto changed = [&](std::size_t line, std::string_view shown,
                           const TaskChange& change) {
    const auto edit = ChangeTask(source, line, shown, change, kNow.day);
    return edit ? Applied(source, *edit) : "none";
  };
  CHECK(changed(3, text, {.done = true}) ==
        "- [ ] a due:2026-12-01\nx\n- [x] a due:2026-12-01\n  - [ ] b\n");
  // Lines were added above since then.
  CHECK(changed(9, text, {.done = true, .move = true, .due = kFriday}) ==
        "- [ ] a due:2026-12-01\nx\n- [x] a due:2027-01-01\n  - [ ] b\n");
  CHECK(changed(1, text, {.done = std::nullopt, .move = true}) ==
        "- [ ] a\nx\n- [ ] a due:2026-12-01\n  - [ ] b\n");
  CHECK(changed(4, "  - [ ] b", {.done = true}) ==
        "- [ ] a due:2026-12-01\nx\n- [ ] a due:2026-12-01\n  - [x] b\n");
  CHECK(changed(1, "- [ ] a due:2026-12-02", {.done = true}) == "none");
  CHECK(changed(2, "x", {.done = true}) == "none");
}

TEST_CASE("tasks: ticking moves one that repeats") {
  // Today is 2026-12-29.
  const std::tuple<const char*, const char*, const char*> table[] = {
      {"- [ ] A|", "- [x] A|", ""},
      {"- [x] A| due:2026-12-01 every:day", "- [ ] A| due:2026-12-01 every:day",
       ""},
      {"- [ ] A| due:2026-12-29 at:21:00 every:month b",
       "- [ ] A| due:2027-01-29 at:21:00 every:month b", "2027-01-29"},
      // It says itself how it repeats, but only with a date.
      {"- [ ] A every:day|", "- [x] A every:day|", ""},
      {"- [ ] A `every:day` due:2026-12-29|",
       "- [x] A `every:day` due:2026-12-29|", ""},
      {"- [ ] every:2weeks A due:2026-12-28|",
       "- [ ] every:2weeks A due:2027-01-11|", "2027-01-11"},
      // The 31st stays so after a shorter month.
      {"b\n  - [ ] A due:2027-01-31 every:month|\nc",
       "b\n  - [ ] A due:2027-02-28 every:month:31|\nc", "2027-02-28"},
      {"- [ ] A due:2027-02-28 every:month:31|",
       "- [ ] A due:2027-03-31 every:month:31|", "2027-03-31"},
      {"- [ ] A due:2026-12-01 after:3days|",
       "- [ ] A due:2027-01-01 after:3days|", "2027-01-01"},
      {"- [ ] A due:9999-12-31 every:day|", "- [x] A due:9999-12-31 every:day|",
       ""},
  };
  for (const auto& [marked, result, next] : table) {
    CAPTURE(marked);
    std::string source = marked;
    const auto cursor = source.find('|');
    source.erase(cursor, 1);
    const auto tick = mandua::TickTask(source, cursor, kNow.day);
    REQUIRE(tick);
    CHECK(Applied(source, tick->edit).insert(tick->edit.selection_begin, "|") ==
          result);
    CHECK((tick->next ? mandua::WriteDay(tick->next->day) : "") == next);
  }
  CHECK_FALSE(mandua::TickTask("- A due:2026-12-29 every:day", 3, kNow.day));
}

TEST_CASE("tasks: moving one that repeats") {
  // Another day of the month is another one from then on.
  CHECK(Dated("- [ ] A| due:2027-02-28 every:month:31", kFriday) ==
        "- [ ] A| due:2027-01-01 every:month");
  CHECK(Dated("- [ ] A| due:2027-01-01 every:month:31", kFridayNight) ==
        "- [ ] A| due:2027-01-01 at:21:00 every:month:31");

  const std::string line = "- [ ] A due:2026-12-29 every:day";
  const auto changed = [&line](const TaskChange& change) {
    const auto edit = ChangeTask(line, 1, line, change, kNow.day);
    return edit ? Applied(line, *edit) : "none";
  };
  CHECK(changed({.done = true}) == "- [ ] A due:2026-12-30 every:day");
  CHECK(changed({.done = false}) == line);
  CHECK(changed({.done = true, .move = true, .due = kFriday}) ==
        "- [ ] A due:2027-01-01 every:day");
  CHECK(changed({.done = true, .move = true, .due = std::nullopt}) ==
        "- [x] A every:day");
}

TEST_CASE("tasks: adding one to a note") {
  CHECK(AddTask("", "Pay rent", kNow, /*dated=*/true) ==
        "- [ ] Pay rent due:2026-12-29\n");
  CHECK(AddTask("# Tasks\n\n", "Pay rent friday 9pm", kNow, /*dated=*/true) ==
        "# Tasks\n\n- [ ] Pay rent due:2027-01-01 at:21:00\n");
  CHECK(AddTask("- [ ] a\n\n\n", " b\nc due:2027-01-01 ", kNow,
                /*dated=*/true) == "- [ ] a\n- [ ] b c due:2027-01-01\n");
  CHECK(AddTask("text\r\n", "b tomorrow", kNow, /*dated=*/true) ==
        "text\r\n\r\n- [ ] b due:2026-12-30\r\n");
  CHECK_FALSE(AddTask("a", " \n ", kNow, /*dated=*/true));
}

TEST_CASE("tasks: the agenda has what is due until in a week") {
  std::vector<DueTask> all;
  for (const auto& [id, day, time] :
       std::vector<std::tuple<const char*, const char*, int>>{
           {"later", "2027-01-06", 0},
           {"week", "2027-01-05", 0},
           {"whole", "2026-12-29", 0},
           {"night", "2026-12-29", 21},
           {"morning", "2026-12-29", 9},
           {"old", "2026-12-01", 0},
           {"recent", "2026-12-28", 0},
           {"tomorrow", "2026-12-30", 0}}) {
    DueTask one;
    one.id = id;
    one.task.due = Due{*ReadDay(day)};
    if (time > 0) one.task.due->time = std::chrono::hours(time);
    all.push_back(one);
  }
  const auto agenda = MakeAgenda(all, kNow.day);
  const auto ids = [](const std::vector<DueTask>& tasks) {
    std::string text;
    for (const auto& task : tasks) text += task.id + " ";
    return text;
  };
  CHECK(ids(agenda.overdue) == "old recent ");
  CHECK(ids(agenda.today) == "morning night whole ");
  CHECK(ids(agenda.soon) == "tomorrow week ");
}

TEST_CASE("tasks: the live view tells the words that a label stands for") {
  const std::string source =
      "- [ ] a due:2027-01-01 at:21:00 b\n- [x] at:10:00 c due:2027-01-02\n"
      "- [ ] `due:2027-01-01`\ndue:2027-01-01\n";
  const auto dates = ViewLive(source).dates;
  REQUIRE(dates.size() == 2);
  CHECK(source.substr(dates[0].begin, dates[0].end - dates[0].begin) ==
        "due:2027-01-01 at:21:00");
  CHECK(dates[0].due == kFridayNight);
  CHECK_FALSE(dates[0].done);
  // Its time is not beside it, and stays as it is written.
  CHECK(source.substr(dates[1].begin, dates[1].end - dates[1].begin) ==
        "due:2027-01-02");
  CHECK(dates[1].done);

  const std::string repeated =
      "- [ ] a due:2027-01-01 every:month at:21:00 b\n";
  const auto one = ViewLive(repeated).dates.at(0);
  CHECK(repeated.substr(one.begin, one.end - one.begin) ==
        "due:2027-01-01 every:month at:21:00");
  CHECK(one.repeat == mandua::ReadRepeat("every:month"));
}

TEST_CASE("tasks: what is due in all notes") {
  TemporaryDirectory temporary;
  mandua::Workspace workspace(temporary.Path());
  const auto write = [&](const std::string& id, const std::string& text) {
    workspace.Create(id);
    workspace.Save(id, *workspace.Read(id), text);
  };
  write("Home/Boiler",
        "- [ ] Call due:2026-12-29\n- [x] Paid due:2026-12-29\n");
  write("Garden", "x\n- [ ] Fix **line** due:2026-12-27 at:09:00\n");
  write("Far", "- [ ] Later due:2027-06-01\n");
  auto agenda = workspace.DueTasks(kNow.day);
  REQUIRE(agenda.overdue.size() == 1);
  CHECK(agenda.overdue[0].id == "Garden");
  CHECK(agenda.overdue[0].task.line == 2);
  CHECK(agenda.overdue[0].task.title == "Fix line");
  CHECK(agenda.overdue[0].task.due ==
        Due{*ReadDay("2026-12-27"), DayTime(9 * 60)});
  REQUIRE(agenda.today.size() == 1);
  CHECK(agenda.today[0].id == "Home/Boiler");
  CHECK(agenda.soon.empty());

  const auto& old = agenda.overdue[0];
  const auto changed = workspace.EditTask(
      old.id, old.task.line, old.task.source, {.done = true}, kNow.day);
  REQUIRE(changed);
  CHECK(workspace.Read("Garden") == changed->second);
  CHECK(changed->second == "x\n- [x] Fix **line** due:2026-12-27 at:09:00\n");
  CHECK(workspace.DueTasks(kNow.day).overdue.empty());
  // The line is another one now, so nothing is written.
  CHECK_FALSE(workspace.EditTask(old.id, old.task.line, old.task.source,
                                 {.done = true}, kNow.day));
  CHECK_FALSE(
      workspace.EditTask("None", 1, "- [ ] a", {.done = true}, kNow.day));

  CHECK(workspace.AddTask("Tasks", "Pay rent", kNow, /*dated=*/true) ==
        "- [ ] Pay rent due:2026-12-29");
  CHECK(workspace.AddTask("Tasks", "Pay more tomorrow", kNow) ==
        "- [ ] Pay more due:2026-12-30");
  CHECK(workspace.Read("Tasks") ==
        "# Tasks\n\n- [ ] Pay rent due:2026-12-29\n"
        "- [ ] Pay more due:2026-12-30\n");
  CHECK_THROWS_AS(workspace.AddTask("Tasks", " ", kNow), std::invalid_argument);
  agenda = workspace.DueTasks(kNow.day);
  CHECK(agenda.today.size() == 2);
  CHECK(agenda.soon.size() == 1);
  workspace.Trash("Tasks");
  CHECK(workspace.DueTasks(kNow.day).soon.empty());
}

TEST_CASE("tasks: what is due among ten thousand notes comes at once",
          "[time]") {
  TemporaryDirectory temporary;
  // Files written just now would be read again each time.
  const auto before =
      std::filesystem::file_time_type::clock::now() - std::chrono::hours(1);
  for (int i = 0; i < 10000; ++i) {
    const auto path = temporary.Path() / ("n" + std::to_string(i) + ".md");
    std::ofstream(path) << "# Note\n\nSome text\n\n- [ ] Do it due:20"
                        << (i % 100 == 0 ? "26" : "40")
                        << "-12-29\n- [ ] Other\n";
    std::filesystem::last_write_time(path, before);
  }
  std::filesystem::create_directory(temporary.Path() / "Tasks");
  for (int i = 0; i < 10; ++i) {
    const auto path =
        temporary.Path() / "Tasks" / ("l" + std::to_string(i) + ".md");
    std::ofstream list(path);
    for (int j = 0; j < 100; ++j) list << "- [ ] Task " << j << "\n";
    list.close();
    std::filesystem::last_write_time(path, before);
  }
  mandua::Workspace workspace(temporary.Path());
  CHECK(workspace.DueTasks(kNow.day).today.size() == 100);
  // The fastest of some, as the device may be busy with something else.
  std::chrono::duration<double, std::milli> spent = std::chrono::hours(1);
  for (int i = 0; i < 5; ++i) {
    workspace.InvalidateIndex();
    const auto start = std::chrono::steady_clock::now();
    CHECK(workspace.DueTasks(kNow.day).today.size() == 100);
    spent = std::min<std::chrono::duration<double, std::milli>>(
        spent, std::chrono::steady_clock::now() - start);
  }
  CHECK(spent.count() < 100);

  using Kind = mandua::TaskScope::Kind;
  mandua::TasksView view(workspace);
  for (const auto& scope :
       {mandua::TaskScope{Kind::kHome}, mandua::TaskScope{Kind::kUpcoming},
        mandua::TaskScope{Kind::kNote, "Tasks/l3"}}) {
    spent = std::chrono::hours(1);
    for (int i = 0; i < 5; ++i) {
      workspace.InvalidateIndex();
      const auto start = std::chrono::steady_clock::now();
      view.Show(scope, kNow);
      spent = std::min<std::chrono::duration<double, std::milli>>(
          spent, std::chrono::steady_clock::now() - start);
    }
    CHECK(view.Rows().size() > 5);
    CHECK(spent.count() < 100);
  }
}

TEST_CASE("tasks: the place of one is found after the note changed") {
  mandua::Task task;
  task.line = 2;
  task.source = "- [ ] b";
  CHECK(mandua::EndOfTask("a\n- [ ] b\nc", task) == 9);
  CHECK(mandua::EndOfTask("a\r\n- [ ] b\r\nc", task) == 10);
  CHECK(mandua::EndOfTask("- [ ] b\n\n\n- [ ] b", task) == 7);
  CHECK(mandua::EndOfTask("\n\nx\n- [ ] b", task) == 11);
  CHECK(mandua::EndOfTask("a\nother\nc", task) == 7);
  CHECK(mandua::EndOfTask("a", task) == 1);
}
