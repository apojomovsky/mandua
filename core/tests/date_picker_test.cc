#include "mandua/date_picker.h"

#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace {

using mandua::CalendarPage;
using mandua::DateChoices;
using mandua::DatePicker;
using mandua::DayTime;
using mandua::Due;
using mandua::Moment;
using mandua::ReadDay;
using mandua::ReadReminds;
using mandua::ReadTimeField;
using mandua::WriteDay;
using Part = mandua::DatePicker::Part;

// A Tuesday.
const Moment kNow{*ReadDay("2026-12-29"), DayTime(10 * 60)};

std::string Written(const DatePicker& picker) {
  const auto answer = picker.Answer();
  if (!answer) return "nothing";
  if (!answer->due) return "no date";
  return WriteDay(answer->due->day) +
         (answer->due->time ? " " + mandua::WriteTime(*answer->due->time) : "");
}

std::vector<std::string> Labels(const std::string& query) {
  std::vector<std::string> labels;
  for (const auto& choice : DateChoices(query, kNow)) {
    labels.push_back(choice.label + "|" + choice.detail);
  }
  return labels;
}

}  // namespace

TEST_CASE("date picker: the usual days are offered") {
  CHECK(Labels("") ==
        std::vector<std::string>{"Today|Tue 29 Dec", "Tomorrow|Wed 30 Dec",
                                 "This weekend|Sat 2 Jan",
                                 "Next week|Mon 4 Jan", "No date|Del"});
  // On a Sunday the weekend is not over.
  const auto sunday = DateChoices("", {*ReadDay("2027-01-03")});
  CHECK(sunday[2].detail == "Sun 3 Jan");
  CHECK(sunday[3].detail == "Mon 4 Jan");
}

TEST_CASE("date picker: typing filters, and a date goes first") {
  CHECK(Labels("week") == std::vector<std::string>{"This weekend|Sat 2 Jan",
                                                   "Next week|Mon 4 Jan"});
  CHECK(Labels("fri 9pm") ==
        std::vector<std::string>{"Fri 1 Jan 2027, 21:00|"});
  // Said once, even if the list has it.
  CHECK(Labels("tomorrow") == std::vector<std::string>{"Wed 30 Dec 2026|"});
  CHECK(Labels("no date") == std::vector<std::string>{"No date|Del"});
  CHECK(Labels("zzz").empty());
}

TEST_CASE("date picker: a time is read in its field") {
  CHECK(ReadTimeField("21:00", kNow) == DayTime(21 * 60));
  CHECK(ReadTimeField(" 9pm ", kNow) == DayTime(21 * 60));
  CHECK(ReadTimeField("8", kNow) == DayTime(8 * 60));
  for (const char* wrong : {"", "24", "-1", "friday", "fri 9pm", "x"}) {
    CAPTURE(wrong);
    CHECK_FALSE(ReadTimeField(wrong, kNow));
  }
}

TEST_CASE("date picker: a page of the calendar holds its month") {
  const auto january = CalendarPage(*ReadDay("2027-01-15"));
  CHECK(WriteDay(january.front()) == "2026-12-28");
  CHECK(WriteDay(january.back()) == "2027-02-07");
  // It begins on a Monday and takes four weeks.
  const auto february = CalendarPage(*ReadDay("2027-02-01"));
  CHECK(WriteDay(february.front()) == "2027-02-01");
}

TEST_CASE("date picker: the list is chosen with few keys") {
  DatePicker picker(kNow);
  CHECK(Written(picker) == "2026-12-29");
  picker.Step(1);
  CHECK(Written(picker) == "2026-12-30");
  picker.Step(-2);
  CHECK(Written(picker) == "no date");
  CHECK_FALSE(picker.Chosen());
  picker.Step(1);
  CHECK(Written(picker) == "2026-12-29");
  picker.SetQuery("zzz");
  CHECK(Written(picker) == "nothing");
  picker.Step(1);
  picker.SetQuery("14 jan");
  CHECK(Written(picker) == "2027-01-14");
  CHECK(WriteDay(picker.Month()) == "2027-01-14");
}

TEST_CASE("date picker: the calendar moves by days, weeks and months") {
  DatePicker picker(kNow);
  picker.MoveMonth(1);
  // Only turns the page, as the keyboard is in the list.
  CHECK(Written(picker) == "2026-12-29");
  CHECK(picker.Month() == *ReadDay("2027-01-29"));
  picker.GoTo(Part::kCalendar);
  picker.MoveDay(7);
  CHECK(Written(picker) == "2027-01-05");
  picker.MoveMonth(-1);
  CHECK(Written(picker) == "2026-12-05");
  picker.Pick(*ReadDay("2027-03-03"));
  CHECK(Written(picker) == "2027-03-03");
  // The list takes over again.
  picker.Select(1);
  CHECK(Written(picker) == "2026-12-30");
  picker.Step(-2);
  picker.GoTo(Part::kCalendar);
  CHECK(Written(picker) == "2026-12-30");
  CHECK(picker.Where() == Part::kCalendar);
}

TEST_CASE("date picker: the time is kept unless another is typed") {
  DatePicker picker(kNow, Due{*ReadDay("2026-12-20"), DayTime(21 * 60)});
  CHECK(picker.Time() == "21:00");
  CHECK(Written(picker) == "2026-12-29 21:00");
  // The field may say again what it has.
  picker.SetTime("21:00");
  CHECK(Written(picker) == "2026-12-29 21:00");
  // A new time alone keeps the day of the task.
  picker.SetTime("8");
  CHECK(Written(picker) == "2026-12-20 08:00");
  CHECK_FALSE(picker.Listed());
  picker.Select(0);
  CHECK(picker.Listed());
  CHECK(Written(picker) == "2026-12-29 08:00");
  picker.SetTime("late");
  CHECK_FALSE(picker.TimeIsValid());
  CHECK(Written(picker) == "nothing");
  picker.SetTime(" ");
  CHECK(Written(picker) == "2026-12-29");
  picker.SetTime("8");
  picker.SetQuery("fri 9pm");
  CHECK(Written(picker) == "2027-01-01 21:00");
  // A time alone keeps the day.
  picker.SetQuery("7pm");
  CHECK(Written(picker) == "2026-12-20 19:00");
  picker.SetQuery("no date");
  CHECK(Written(picker) == "no date");
}

TEST_CASE("date picker: the usual times are chosen and taken off") {
  DatePicker picker(kNow);
  CHECK(picker.Summary() == "Tue 29 Dec 2026");
  picker.ToggleTime(DayTime(21 * 60));
  CHECK(picker.Time() == "21:00");
  CHECK(picker.Summary() == "Tue 29 Dec 2026, 21:00");
  picker.Pick(*ReadDay("2027-01-01"));
  CHECK(Written(picker) == "2027-01-01 21:00");
  picker.ToggleTime(DayTime(18 * 60));
  CHECK(Written(picker) == "2027-01-01 18:00");
  picker.ToggleTime(DayTime(18 * 60));
  CHECK(Written(picker) == "2027-01-01");
  // With keys, and with none past the ends.
  picker.StepTime(1);
  CHECK(picker.Time() == "09:00");
  picker.StepTime(-1);
  CHECK(picker.Time().empty());
  picker.StepTime(-1);
  CHECK(picker.Time() == "21:00");
  picker.SetTime("14:30");
  picker.StepTime(-1);
  CHECK(picker.Time() == "13:00");
  picker.StepTime(1);
  picker.StepTime(1);
  picker.StepTime(1);
  CHECK(picker.Time().empty());
  picker.SetTime("late");
  CHECK(picker.Summary() == "No such time");
  picker.SetTime("");
  picker.SetQuery("zzz");
  CHECK(picker.Summary() == "No such date");
  picker.SetQuery("no date");
  CHECK(picker.Summary() == "No date");
  CHECK_FALSE(picker.ChosenTime());
}

TEST_CASE("date picker: the last time that was said counts") {
  DatePicker picker(kNow);
  picker.SetQuery("fri 9pm");
  CHECK(picker.ChosenTime() == DayTime(21 * 60));
  picker.ToggleTime(DayTime(13 * 60));
  CHECK(Written(picker) == "2027-01-01 13:00");
  picker.SetQuery("sat 9pm");
  CHECK(Written(picker) == "2027-01-02 21:00");
  // Taking off the one that was typed in the list.
  picker.SetTime("");
  picker.SetQuery("sat 9pm");
  picker.ToggleTime(DayTime(21 * 60));
  CHECK(Written(picker) == "2027-01-02");
}

TEST_CASE("date picker: a time alone is the next time that it comes") {
  DatePicker picker(kNow);
  // It is ten; nine is tomorrow, also while it is being typed.
  picker.SetTime("2");
  CHECK(Written(picker) == "2026-12-30 02:00");
  picker.SetTime("21");
  CHECK(Written(picker) == "2026-12-29 21:00");
  CHECK(picker.Listed());
  picker.ToggleTime(DayTime(9 * 60));
  CHECK(Written(picker) == "2026-12-30 09:00");
  // A day that was chosen stays.
  picker.Select(0);
  picker.ToggleTime(DayTime(13 * 60));
  picker.ToggleTime(DayTime(9 * 60));
  CHECK(Written(picker) == "2026-12-29 09:00");
}

TEST_CASE("date picker: the reminders depend on whether there is a time") {
  const auto labels = [](const DatePicker& picker) {
    std::string all;
    for (const auto& one : picker.Reminders()) {
      all += (one.chosen ? "[" : "") + one.label + (one.chosen ? "] " : " ");
    }
    return all;
  };
  DatePicker picker(kNow);
  CHECK(labels(picker) == "At 09:00 At 18:00 [No] ");
  picker.ToggleRemind(0);
  CHECK(picker.Summary() == "Tue 29 Dec 2026, reminds at 09:00");
  picker.ToggleTime(DayTime(21 * 60));
  CHECK(labels(picker) == "[At the time] 10 min 30 min 1 hour 1 day No ");
  CHECK(picker.Summary() == "Tue 29 Dec 2026, 21:00");
  // Several at once.
  picker.ToggleRemind(3);
  picker.ToggleRemind(4);
  CHECK(labels(picker) == "[At the time] 10 min 30 min [1 hour] [1 day] No ");
  CHECK(picker.Summary() == "Tue 29 Dec 2026, 21:00, 3 reminders");
  CHECK(picker.Answer()->due->reminds == ReadReminds("remind:0m,1h,1d"));
  picker.ToggleRemind(9);
  picker.ToggleRemind(0);
  picker.ToggleRemind(4);
  CHECK(picker.Summary() == "Tue 29 Dec 2026, 21:00, reminds 1 hour before");
  // Taking the last one off is never, and so is saying it.
  picker.ToggleRemind(3);
  CHECK(labels(picker) == "At the time 10 min 30 min 1 hour 1 day [No] ");
  CHECK(picker.Answer()->due->reminds == ReadReminds("remind:no"));
  picker.ToggleRemind(0);
  CHECK(picker.Answer()->due->reminds.empty());
  picker.ToggleRemind(1);
  picker.ToggleRemind(5);
  CHECK(picker.Answer()->due->reminds == ReadReminds("remind:no"));
  // Each keeps its own.
  picker.SetTime("");
  CHECK(labels(picker) == "[At 09:00] At 18:00 No ");
  picker.SetQuery("no date");
  CHECK(picker.Reminders().empty());
  picker.StepRemind(1);
  picker.ToggleRemind(picker.RemindAt());
  CHECK_FALSE(picker.Answer()->due);
}

TEST_CASE("date picker: the keyboard goes along the reminders") {
  DatePicker picker(kNow, Due{kNow.day, DayTime(21 * 60)});
  picker.StepRemind(-1);
  CHECK(picker.RemindAt() == 0);
  for (int i = 0; i < 9; ++i) picker.StepRemind(1);
  CHECK(picker.RemindAt() == 5);
  CHECK(picker.Summary() == "Tue 29 Dec 2026, 21:00");
  picker.SetTime("");
  CHECK(picker.RemindAt() == 2);
}

TEST_CASE("date picker: reminders of other lengths stay among them") {
  const Due before{kNow.day, DayTime(21 * 60),
                   ReadReminds("remind:45m,1h,08:00")};
  DatePicker picker(kNow, before);
  CHECK(picker.Answer()->due->reminds == before.reminds);
  REQUIRE(picker.Reminders().size() == 8);
  CHECK(picker.Reminders()[3].label == "45 min");
  CHECK(picker.Reminders()[6].label == "At 08:00");
  picker.ToggleRemind(3);
  CHECK(picker.Answer()->due->reminds == ReadReminds("remind:1h,08:00"));
  CHECK(picker.Reminders().size() == 8);

  // The task keeps its day if only this changes.
  DatePicker later(kNow, Due{*ReadDay("2027-01-04")});
  later.ToggleRemind(1);
  CHECK(later.Summary() == "Mon 4 Jan 2027, reminds at 18:00");
}
