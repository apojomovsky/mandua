#include "mandua/repeat.h"

#include <string>
#include <tuple>

#include <catch2/catch_test_macros.hpp>

#include "mandua/language.h"

namespace {

using mandua::NextAfter;
using mandua::ReadDay;
using mandua::ReadRepeat;
using mandua::Repeat;
using mandua::RepeatName;
using mandua::WriteDay;
using mandua::WriteRepeat;

}  // namespace

TEST_CASE("repeat: words are read and written") {
  const std::tuple<const char*, Repeat, const char*> table[] = {
      {"every:day", {Repeat::Unit::kDay}, "every day"},
      {"every:2weeks", {Repeat::Unit::kWeek, 2}, "every 2 weeks"},
      {"every:month", {Repeat::Unit::kMonth}, "every month"},
      {"every:month:31", {Repeat::Unit::kMonth, 1, false, 31}, "every month"},
      {"every:4years:29", {Repeat::Unit::kYear, 4, false, 29}, "every 4 years"},
      {"after:3days", {Repeat::Unit::kDay, 3, true}, "3 days after it is done"},
      {"after:year", {Repeat::Unit::kYear, 1, true}, "a year after it is done"},
  };
  for (const auto& [word, repeat, name] : table) {
    CAPTURE(word);
    CHECK(ReadRepeat(word) == repeat);
    CHECK(WriteRepeat(repeat) == word);
    CHECK(RepeatName(repeat) == name);
  }
  CHECK(ReadRepeat("every:1month") == ReadRepeat("every:month"));
  CHECK(ReadRepeat("every:2day") == ReadRepeat("every:2days"));
  for (const auto* other :
       {"", "every", "every:", "every:one", "every:0days", "every:1000days",
        "every:-1day", "every:days2", "every:daily", "every:week:3",
        "every:month:", "every:month:32", "every:month:0", "every:month:1x",
        "after:month:3", "Every:day", "every:2"}) {
    CAPTURE(other);
    CHECK_FALSE(ReadRepeat(other));
  }
}

TEST_CASE("repeat: the next date") {
  const std::tuple<const char*, const char*, const char*, const char*,
                   const char*>
      table[] = {
          // Due, how it repeats, today, next, and how from then on.
          {"2026-12-29", "every:day", "2026-12-29", "2026-12-30", "every:day"},
          // Done before its date, it is that one that is done.
          {"2027-01-05", "every:week", "2026-12-29", "2027-01-12",
           "every:week"},
          // What was missed is skipped; today is not past.
          {"2026-10-05", "every:month", "2026-12-29", "2027-01-05",
           "every:month"},
          {"2026-12-01", "every:week", "2026-12-29", "2026-12-29",
           "every:week"},
          {"2026-12-01", "every:3days", "2026-12-29", "2026-12-31",
           "every:3days"},
          {"1999-12-31", "every:day", "2026-12-29", "2026-12-29", "every:day"},
          {"2020-01-31", "every:month", "2026-12-29", "2026-12-31",
           "every:month"},
          // Short months.
          {"2027-01-31", "every:month", "2027-01-31", "2027-02-28",
           "every:month:31"},
          {"2027-02-28", "every:month:31", "2027-02-28", "2027-03-31",
           "every:month:31"},
          {"2027-03-31", "every:month:31", "2027-03-31", "2027-04-30",
           "every:month:31"},
          {"2027-02-28", "every:month:30", "2027-05-01", "2027-05-30",
           "every:month:30"},
          {"2028-02-29", "every:year", "2028-02-29", "2029-02-28",
           "every:year:29"},
          {"2031-02-28", "every:year:29", "2031-03-01", "2032-02-29",
           "every:year:29"},
          // From when it is done.
          {"2026-10-05", "after:3days", "2026-12-29", "2027-01-01",
           "after:3days"},
          {"2027-10-05", "after:month", "2027-01-31", "2027-02-28",
           "after:month"},
      };
  for (const auto& [due, repeat, today, next, then] : table) {
    CAPTURE(due, repeat, today);
    const auto found = NextAfter({*ReadDay(due), mandua::DayTime(60)},
                                 *ReadRepeat(repeat), *ReadDay(today));
    REQUIRE(found);
    CHECK(WriteDay(found->due.day) == next);
    CHECK(found->due.time == mandua::DayTime(60));
    CHECK(WriteRepeat(found->repeat) == then);
  }
  CHECK_FALSE(NextAfter({*ReadDay("9999-12-31")}, *ReadRepeat("every:day"),
                        *ReadDay("2026-12-29")));
}

TEST_CASE("repeat: it is part of the name of a date") {
  CHECK(mandua::WithRepeat("Today", std::nullopt) == "Today");
  CHECK(mandua::WithRepeat("Today", ReadRepeat("every:month")) ==
        "Today, every month");
}
