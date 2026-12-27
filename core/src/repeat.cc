#include "mandua/repeat.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <utility>

#include "mandua/language.h"

namespace mandua {
namespace {

constexpr std::string_view kEvery = "every:";
constexpr std::string_view kAfter = "after:";
constexpr int kMostDays = 31;
constexpr int kMonths = 12;

// In the order of Repeat::Unit.
constexpr std::array<std::string_view, 4> kUnits = {"day", "week", "month",
                                                    "year"};

bool HasMonths(Repeat::Unit unit) {
  return unit == Repeat::Unit::kMonth || unit == Repeat::Unit::kYear;
}

// Takes a number of up to three digits from the beginning; 0 if none.
int TakeNumber(std::string_view& text) {
  int number = 0;
  const auto most = text.substr(0, 3);
  const auto [end, error] =
      std::from_chars(most.data(), most.data() + most.size(), number);
  if (error != std::errc() || number < 1) return 0;
  text.remove_prefix(static_cast<std::size_t>(end - most.data()));
  return number;
}

// The day that is some times later; from the first one, so that a short month
// on the way changes nothing.
Day Later(Day from, const Repeat& repeat, int times) {
  const int count = repeat.count * times;
  if (repeat.unit == Repeat::Unit::kDay) return AddDays(from, count);
  if (repeat.unit == Repeat::Unit::kWeek) return AddDays(from, count * 7);
  const Day day = AddMonths(
      from, repeat.unit == Repeat::Unit::kYear ? count * kMonths : count);
  if (!repeat.day) return day;
  const auto last = std::chrono::year_month_day_last(
                        day.year(), std::chrono::month_day_last(day.month()))
                        .day();
  return {day.year(), day.month(),
          std::min(std::chrono::day(static_cast<unsigned>(*repeat.day)), last)};
}

}  // namespace

std::optional<Repeat> ReadRepeat(std::string_view word) {
  Repeat repeat;
  repeat.after = word.starts_with(kAfter);
  if (!repeat.after && !word.starts_with(kEvery)) return std::nullopt;
  word.remove_prefix(kEvery.size());
  if (!word.empty() && word.front() >= '0' && word.front() <= '9') {
    repeat.count = TakeNumber(word);
    if (repeat.count == 0) return std::nullopt;
  }
  const auto unit =
      std::find_if(kUnits.begin(), kUnits.end(), [word](std::string_view name) {
        return word.starts_with(name);
      });
  if (unit == kUnits.end()) return std::nullopt;
  repeat.unit = static_cast<Repeat::Unit>(unit - kUnits.begin());
  word.remove_prefix(unit->size());
  if (word.starts_with('s')) word.remove_prefix(1);
  if (word.empty()) return repeat;
  if (repeat.after || !HasMonths(repeat.unit) || word.front() != ':') {
    return std::nullopt;
  }
  word.remove_prefix(1);
  repeat.day = TakeNumber(word);
  if (!word.empty() || *repeat.day < 1 || *repeat.day > kMostDays) {
    return std::nullopt;
  }
  return repeat;
}

std::string WriteRepeat(const Repeat& repeat) {
  std::string word(repeat.after ? kAfter : kEvery);
  if (repeat.count > 1) word += std::to_string(repeat.count);
  word += kUnits[static_cast<std::size_t>(repeat.unit)];
  if (repeat.count > 1) word += "s";
  if (repeat.day) word += ":" + std::to_string(*repeat.day);
  return word;
}

std::string RepeatName(const Repeat& repeat) {
  const auto count = static_cast<std::size_t>(repeat.count);
  if (repeat.after) {
    switch (repeat.unit) {
      case Repeat::Unit::kDay:
        return Trn(count, "a day after it is done",
                   "{0} days after it is done");
      case Repeat::Unit::kWeek:
        return Trn(count, "a week after it is done",
                   "{0} weeks after it is done");
      case Repeat::Unit::kMonth:
        return Trn(count, "a month after it is done",
                   "{0} months after it is done");
      case Repeat::Unit::kYear:
        return Trn(count, "a year after it is done",
                   "{0} years after it is done");
    }
  }
  switch (repeat.unit) {
    case Repeat::Unit::kDay:
      return Trn(count, "every day", "every {0} days");
    case Repeat::Unit::kWeek:
      return Trn(count, "every week", "every {0} weeks");
    case Repeat::Unit::kMonth:
      return Trn(count, "every month", "every {0} months");
    case Repeat::Unit::kYear:
      break;
  }
  return Trn(count, "every year", "every {0} years");
}

std::string WithRepeat(std::string date, const std::optional<Repeat>& repeat) {
  if (repeat) date += ", " + RepeatName(*repeat);
  return date;
}

std::optional<NextDue> NextAfter(const Due& due, const Repeat& repeat,
                                 Day today) {
  NextDue next{due, repeat};
  if (repeat.after) {
    next.due.day = Later(today, repeat, 1);
  } else {
    // Close to today at once, as it may be years late.
    int times = 1;
    if (const int late = DaysBetween(due.day, today); late > 0) {
      constexpr std::array<int, 4> longest = {1, 7, 31, 366};
      times =
          std::max(1, late / (longest[static_cast<std::size_t>(repeat.unit)] *
                              repeat.count));
    }
    while (Later(due.day, repeat, times) < today) ++times;
    next.due.day = Later(due.day, repeat, times);
    if (HasMonths(repeat.unit) && !repeat.day &&
        next.due.day.day() != due.day.day()) {
      next.repeat.day = static_cast<int>(static_cast<unsigned>(due.day.day()));
    }
  }
  if (!ReadDay(WriteDay(next.due.day))) return std::nullopt;
  return next;
}

}  // namespace mandua
