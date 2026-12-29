#include "mandua/remind.h"

#include <cstdlib>
#include <ctime>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mandua/dates.h"
#include "mandua/tasks.h"

namespace {

using mandua::DayTime;
using mandua::Due;
using mandua::InstantOf;
using mandua::MomentOf;
using mandua::ReadDay;
using mandua::ReadReminds;
using mandua::Remind;
using mandua::RemindName;
using mandua::RemindsAt;
using mandua::SetDue;
using mandua::WriteReminds;

const Due kEvening{*ReadDay("2027-01-01"), DayTime(21 * 60)};

// The device in another zone while it lives.
class Zone {
 public:
  explicit Zone(const char* name) {
    if (const char* before = std::getenv("TZ")) before_ = before;
    Set(name);
  }
  ~Zone() { Set(before_.c_str()); }
  Zone(const Zone&) = delete;
  Zone& operator=(const Zone&) = delete;

 private:
  static void Set(const char* name) {
#ifdef _WIN32
    _putenv_s("TZ", name);
    _tzset();
#else
    *name == '\0' ? unsetenv("TZ") : setenv("TZ", name, 1);
    tzset();
#endif
  }
  std::string before_;
};

// Each of them, or `never`.
std::string When(Due due, const char* word) {
  if (*word != '\0') due.reminds = ReadReminds(word);
  std::string all;
  for (const auto& at : RemindsAt(due)) {
    const auto moment = MomentOf(at);
    if (!all.empty()) all += ", ";
    all += mandua::WriteDay(moment.day) + " " + mandua::WriteTime(moment.time);
  }
  return all.empty() ? "never" : all;
}

std::string Dated(const std::string& line, const std::optional<Due>& due) {
  const auto edit = SetDue(line, 0, 0, due);
  return edit ? edit->text : line;
}

}  // namespace

TEST_CASE("remind: words are read and written") {
  for (const char* word :
       {"remind:10m", "remind:90m", "remind:1h", "remind:1d", "remind:09:00",
        "remind:no", "remind:45m", "remind:2w", "remind:10d", "remind:0m",
        "remind:0m,10m,1h,1d", "remind:1h,09:00"}) {
    CAPTURE(word);
    REQUIRE_FALSE(ReadReminds(word).empty());
    CHECK(WriteReminds(ReadReminds(word)) == word);
  }
  CHECK(WriteReminds(ReadReminds("remind:120m")) == "remind:2h");
  CHECK(WriteReminds(ReadReminds("remind:14d")) == "remind:2w");
  CHECK(WriteReminds(ReadReminds("remind:09:00,1d,60m,1h")) ==
        "remind:1h,1d,09:00");
  for (const char* word :
       {"remind:", "remind:m", "remind:-1h", "remind:1y", "remind:w",
        "remind:1000m", "remind:25:00", "remind:never", "remind:1 h", "10m",
        "remind:1h,", "remind:,1h", "remind:1h,no", "remind:1h,soon"}) {
    CAPTURE(word);
    CHECK(ReadReminds(word).empty());
  }
  CHECK(RemindName(ReadReminds("remind:1h")) == "reminds 1 hour before");
  CHECK(RemindName(ReadReminds("remind:2d")) == "reminds 2 days before");
  CHECK(RemindName(ReadReminds("remind:1w")) == "reminds 1 week before");
  CHECK(RemindName(ReadReminds("remind:2w")) == "reminds 2 weeks before");
  CHECK(RemindName(ReadReminds("remind:09:00")) == "reminds at 09:00");
  CHECK(RemindName(ReadReminds("remind:0m")) == "reminds at the time");
  CHECK(RemindName(ReadReminds("remind:0m,1h")) == "2 reminders");
  CHECK(RemindName({Remind{}}) == "no reminder");
}

TEST_CASE("remind: when it is") {
  CHECK(When(kEvening, "") == "2027-01-01 21:00");
  CHECK(When(kEvening, "remind:10m") == "2027-01-01 20:50");
  CHECK(When(kEvening, "remind:22h") == "2026-12-31 23:00");
  CHECK(When(kEvening, "remind:1d") == "2026-12-31 21:00");
  CHECK(When(kEvening, "remind:09:00") == "2027-01-01 09:00");
  CHECK(When(kEvening, "remind:no") == "never");
  CHECK(When(kEvening, "remind:0m,1h,1d") ==
        "2026-12-31 21:00, 2027-01-01 20:00, 2027-01-01 21:00");
  // Two ways of saying the same instant are one.
  CHECK(When(kEvening, "remind:1h,20:00") == "2027-01-01 20:00");
  const Due day{kEvening.day};
  CHECK(When(day, "") == "never");
  CHECK(When(day, "remind:1h") == "never");
  CHECK(When(day, "remind:09:00") == "2027-01-01 09:00");
  // Days need no hour: they are in the morning.
  CHECK(When(day, "remind:1d,1h,1w") == "2026-12-25 09:00, 2026-12-31 09:00");
  CHECK(When(kEvening, "remind:1w") == "2026-12-25 21:00");
}

TEST_CASE("remind: the hour is that of where the device is") {
  std::chrono::minutes apart;
  {
    const Zone here("UTC0");
    const auto at = RemindsAt(kEvening).at(0);
    const Zone there("XXX3");
    CHECK(When(kEvening, "") == "2027-01-01 21:00");
    apart = RemindsAt(kEvening).at(0) - at;
  }
  CHECK(apart == std::chrono::hours(3));
}

TEST_CASE("remind: around a change of the clocks") {
#ifdef _WIN32
  SKIP("Windows changes the clocks as its settings say, and not a test");
#endif
  // New York: 14 March 2027 has no 02:30, and lasts 23 hours. Windows only
  // knows the rules of the United States.
  const Zone zone("EST5EDT,M3.2.0,M11.1.0");
  const Due morning{*ReadDay("2027-03-14"), DayTime(9 * 60)};
  CHECK(When(morning, "remind:1d") == "2027-03-13 09:00");
  CHECK(When(morning, "remind:8h") == "2027-03-14 00:00");
  const Due skipped{*ReadDay("2027-03-14"), DayTime(2 * 60 + 30)};
  const auto at = RemindsAt(skipped);
  REQUIRE(at.size() == 1);
  CHECK(MomentOf(at[0]).day == skipped.day);
}

TEST_CASE("remind: a task keeps its word, and it is part of the date") {
  const auto tasks = mandua::TasksIn(
      "- [ ] Rent due:2027-01-01 every:month remind:1h at:21:00 now\n"
      "- [ ] Rent due:2027-01-01 remind:1h\n");
  REQUIRE(tasks.size() == 2);
  CHECK(tasks[0].due->reminds == ReadReminds("remind:1h"));
  CHECK(tasks[0].title == "Rent now");
  // It counts back from nothing, so it is text.
  CHECK(tasks[1].due->reminds.empty());
  CHECK(tasks[1].title == "Rent remind:1h");

  auto due = kEvening;
  due.reminds = ReadReminds("remind:10m");
  const std::string dated = "- [ ] Rent due:2027-01-01 at:21:00 remind:10m";
  CHECK(Dated("- [ ] Rent", due) == dated);
  CHECK(Dated(dated, kEvening) == "- [ ] Rent due:2027-01-01 at:21:00");
  CHECK(Dated(dated, std::nullopt) == "- [ ] Rent");
  CHECK(Dated("- [ ] Rent due:2027-01-01 remind:1h", kEvening) ==
        "- [ ] Rent due:2027-01-01 at:21:00");

  const std::string monthly = dated + " every:month";
  const auto tick = mandua::TickTask(monthly, 0, kEvening.day);
  REQUIRE(tick);
  CHECK(tick->next->reminds == due.reminds);
}

TEST_CASE("remind: days before stay without an hour, and hours do not") {
  const auto tasks = mandua::TasksIn(
      "- [ ] Trip due:2027-01-01 remind:1w\n"
      "- [ ] Trip due:2027-01-01 remind:1h\n");
  CHECK(tasks[0].due->reminds == ReadReminds("remind:1w"));
  CHECK(tasks[0].title == "Trip");
  CHECK(tasks[1].due->reminds.empty());
}

TEST_CASE("remind: it may follow a date that is typed") {
  const mandua::Moment now{*ReadDay("2026-12-29"), DayTime(10 * 60)};
  CHECK(mandua::AddTask("", "Rent friday 9pm remind:1h", now, /*dated=*/true) ==
        "- [ ] Rent due:2027-01-01 at:21:00 remind:1h\n");
  CHECK(mandua::AddTask("", "Rent every month on the 1st 9pm remind:1d", now,
                        /*dated=*/true) ==
        "- [ ] Rent due:2027-01-01 at:21:00 remind:1d every:month\n");
  CHECK(mandua::AddTask("", "Rent every:month cada semana", now,
                        /*dated=*/true) ==
        "- [ ] Rent every:month cada semana due:2026-12-29\n");
  CHECK(mandua::AddTask("", "Rent friday remind:09:00", now, /*dated=*/true) ==
        "- [ ] Rent due:2027-01-01 remind:09:00\n");
  CHECK(mandua::AddTask("", "Rent remind:09:00", now, /*dated=*/true) ==
        "- [ ] Rent remind:09:00 due:2026-12-29\n");
}
