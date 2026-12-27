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
using mandua::ReadRemind;
using mandua::Remind;
using mandua::RemindsAt;
using mandua::SetDue;
using mandua::WriteRemind;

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

std::string When(Due due, const char* word) {
  if (*word != '\0') due.remind = ReadRemind(word);
  const auto at = RemindsAt(due);
  if (!at) return "never";
  const auto moment = MomentOf(*at);
  return mandua::WriteDay(moment.day) + " " + mandua::WriteTime(moment.time);
}

std::string Dated(const std::string& line, const std::optional<Due>& due) {
  const auto edit = SetDue(line, 0, 0, due);
  return edit ? edit->text : line;
}

}  // namespace

TEST_CASE("remind: words are read and written") {
  for (const char* word : {"remind:10m", "remind:90m", "remind:1h", "remind:1d",
                           "remind:09:00", "remind:no"}) {
    CAPTURE(word);
    REQUIRE(ReadRemind(word));
    CHECK(WriteRemind(*ReadRemind(word)) == word);
  }
  CHECK(WriteRemind(*ReadRemind("remind:120m")) == "remind:2h");
  for (const char* word :
       {"remind:", "remind:m", "remind:0m", "remind:-1h", "remind:1w",
        "remind:1000m", "remind:25:00", "remind:never", "remind:1 h", "10m"}) {
    CAPTURE(word);
    CHECK_FALSE(ReadRemind(word));
  }
  CHECK(RemindName(*ReadRemind("remind:1h")) == "reminds 1 hour before");
  CHECK(RemindName(*ReadRemind("remind:2d")) == "reminds 2 days before");
  CHECK(RemindName(*ReadRemind("remind:09:00")) == "reminds at 09:00");
  CHECK(RemindName(Remind{}) == "no reminder");
}

TEST_CASE("remind: when it is") {
  CHECK(When(kEvening, "") == "2027-01-01 21:00");
  CHECK(When(kEvening, "remind:10m") == "2027-01-01 20:50");
  CHECK(When(kEvening, "remind:22h") == "2026-12-31 23:00");
  CHECK(When(kEvening, "remind:1d") == "2026-12-31 21:00");
  CHECK(When(kEvening, "remind:09:00") == "2027-01-01 09:00");
  CHECK(When(kEvening, "remind:no") == "never");
  const Due day{kEvening.day};
  CHECK(When(day, "") == "never");
  CHECK(When(day, "remind:1h") == "never");
  CHECK(When(day, "remind:09:00") == "2027-01-01 09:00");
}

TEST_CASE("remind: the hour is that of where the device is") {
  std::chrono::minutes apart;
  {
    const Zone here("UTC0");
    const auto at = *RemindsAt(kEvening);
    const Zone there("XXX3");
    CHECK(When(kEvening, "") == "2027-01-01 21:00");
    apart = *RemindsAt(kEvening) - at;
  }
  CHECK(apart == std::chrono::hours(3));
}

TEST_CASE("remind: around a change of the clocks") {
  // Central Europe: 28 March 2027 has no 02:30, and lasts 23 hours.
  const Zone zone("CET-1CEST,M3.5.0,M10.5.0/3");
  const Due morning{*ReadDay("2027-03-28"), DayTime(9 * 60)};
  CHECK(When(morning, "remind:1d") == "2027-03-27 09:00");
  CHECK(When(morning, "remind:8h") == "2027-03-28 00:00");
  const Due skipped{*ReadDay("2027-03-28"), DayTime(2 * 60 + 30)};
  const auto at = RemindsAt(skipped);
  REQUIRE(at);
  CHECK(MomentOf(*at).day == skipped.day);
}

TEST_CASE("remind: a task keeps its word, and it is part of the date") {
  const auto tasks = mandua::TasksIn(
      "- [ ] Rent due:2027-01-01 every:month remind:1h at:21:00 now\n"
      "- [ ] Rent due:2027-01-01 remind:1h\n");
  REQUIRE(tasks.size() == 2);
  CHECK(tasks[0].due->remind == ReadRemind("remind:1h"));
  CHECK(tasks[0].title == "Rent now");
  // It counts back from nothing, so it is text.
  CHECK_FALSE(tasks[1].due->remind);
  CHECK(tasks[1].title == "Rent remind:1h");

  auto due = kEvening;
  due.remind = ReadRemind("remind:10m");
  const std::string dated = "- [ ] Rent due:2027-01-01 at:21:00 remind:10m";
  CHECK(Dated("- [ ] Rent", due) == dated);
  CHECK(Dated(dated, kEvening) == "- [ ] Rent due:2027-01-01 at:21:00");
  CHECK(Dated(dated, std::nullopt) == "- [ ] Rent");
  CHECK(Dated("- [ ] Rent due:2027-01-01 remind:1h", kEvening) ==
        "- [ ] Rent due:2027-01-01 at:21:00");

  const std::string monthly = dated + " every:month";
  const auto tick = mandua::TickTask(monthly, 0, kEvening.day);
  REQUIRE(tick);
  CHECK(tick->next->remind == due.remind);
}

TEST_CASE("remind: it may follow a date that is typed") {
  const mandua::Moment now{*ReadDay("2026-12-29"), DayTime(10 * 60)};
  CHECK(mandua::AddTask("", "Rent friday 9pm remind:1h", now) ==
        "- [ ] Rent due:2027-01-01 at:21:00 remind:1h\n");
  CHECK(mandua::AddTask("", "Rent friday remind:09:00", now) ==
        "- [ ] Rent due:2027-01-01 remind:09:00\n");
  CHECK(mandua::AddTask("", "Rent remind:09:00", now) ==
        "- [ ] Rent remind:09:00 due:2026-12-29\n");
}
