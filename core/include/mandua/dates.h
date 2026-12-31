#pragma once

#include <chrono>
#include <cstddef>
#include <ctime>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/language.h"
#include "mandua/remind.h"

namespace mandua {

/** @brief A day of the calendar. */
using Day = std::chrono::year_month_day;

/** @brief A time of the day, counted from midnight. */
using DayTime = std::chrono::minutes;

/** @brief When a task without a time reminds, if it does some days before. */
inline constexpr DayTime kMorning = std::chrono::hours(9);

/** @brief A day and a time where the device is. */
struct Moment {
  /** @brief The day. */
  Day day;
  /** @brief The time. */
  DayTime time{0};
};

/** @brief When something is due. */
struct Due {
  /** @brief The day. */
  Day day;
  /** @brief The time, if it matters. */
  std::optional<DayTime> time = std::nullopt;
  /** @brief When to remind, if not as usual. Those that count back from a time
   * are never here without one. */
  Reminds reminds = {};

  /** @brief Compares two dates.
   * @param other Date to compare with.
   * @return True if they are the same.
   */
  bool operator==(const Due& other) const = default;
};

/** @brief Gets the time of the device, in its zone.
 * @return This minute.
 */
[[nodiscard]] Moment Now();

/** @brief Tells what the clock of the device said at a time.
 * @param at The time.
 * @return That minute, in the zone of the device.
 */
[[nodiscard]] Moment MomentOf(std::time_t at);

/** @brief Counts days from a day.
 * @param day The day.
 * @param count How many days later, or earlier if negative.
 * @return That day.
 */
[[nodiscard]] Day AddDays(Day day, int count);

/** @brief Counts months from a day.
 * @param day The day.
 * @param count How many months later.
 * @return The same day of that month, or its last one if it is shorter.
 */
[[nodiscard]] Day AddMonths(Day day, int count);

/** @brief Counts the days between two days.
 * @param from First day.
 * @param to Second day.
 * @return How much later the second one is; negative if it is earlier.
 */
[[nodiscard]] int DaysBetween(Day from, Day to);

/** @brief Reads a day such as `2027-01-31`.
 * @param text Whole text.
 * @return The day, or an empty optional if there is no such day.
 */
[[nodiscard]] std::optional<Day> ReadDay(std::string_view text);

/** @brief Reads a time such as `21:00`.
 * @param text Whole text, with two digits for each.
 * @return The time, or an empty optional if there is no such time.
 */
[[nodiscard]] std::optional<DayTime> ReadTime(std::string_view text);

/** @brief Writes a day as ReadDay takes it.
 * @param day The day.
 * @return Such as `2027-01-31`.
 */
[[nodiscard]] std::string WriteDay(Day day);

/** @brief Writes a time as ReadTime takes it.
 * @param time The time.
 * @return Such as `09:05`.
 */
[[nodiscard]] std::string WriteTime(DayTime time);

/** @brief How a task repeats. */
struct Repeat {
  /** @brief What it counts. */
  enum class Unit {
    /** @brief Days. */
    kDay,
    /** @brief Weeks. */
    kWeek,
    /** @brief Months. */
    kMonth,
    /** @brief Years. */
    kYear,
  };

  /** @brief What it counts. */
  Unit unit = Unit::kDay;
  /** @brief How many of them. */
  int count = 1;
  /** @brief Whether it counts from when it is done, and not from its date. */
  bool after = false;
  /** @brief The day of the month, if some months are too short for it. */
  std::optional<int> day = std::nullopt;

  /** @brief Compares two of them.
   * @param other The other one.
   * @return True if they are the same.
   */
  bool operator==(const Repeat& other) const = default;
};

/** @brief What words say about a date. */
struct Phrase {
  /** @brief The day, if they name one. */
  std::optional<Day> day;
  /** @brief The time, if they name one. */
  std::optional<DayTime> time;
  /** @brief How it repeats, if they say so. */
  std::optional<Repeat> repeat = std::nullopt;

  /** @brief Completes it.
   * @param now The time of the device.
   * @param before When it was due until now, which a time alone keeps.
   * @return When it is due; a time alone is the next one to come.
   */
  [[nodiscard]] Due When(const Moment& now,
                         const std::optional<Due>& before = std::nullopt) const;
};

/** @brief Reads a date as people write it, such as `fri 9pm`.
 *
 * English and Spanish are both understood, whatever the language in use.
 * @param text Whole text, where short forms such as `14/1` count.
 * How a task repeats is no date.
 * @param now The time of the device.
 * @return What it says, or an empty optional if it is something else.
 */
[[nodiscard]] std::optional<Phrase> ReadPhrase(std::string_view text,
                                               const Moment& now);

/** @brief A date found at the end of some text, and maybe how it repeats. */
struct TypedDate {
  /** @brief Byte where its words begin. */
  std::size_t begin;
  /** @brief What they say. */
  Phrase phrase;
};

/** @brief Finds a date at the end of a task that is being typed.
 *
 * It takes less than ReadPhrase, as it must not see dates where there are none.
 * @param text Text of the task, without its marks.
 * @param now The time of the device.
 * @return The longest one, or an empty optional.
 */
[[nodiscard]] std::optional<TypedDate> DateAtEnd(std::string_view text,
                                                 const Moment& now);

/** @brief Names a date in few letters, seen from today.
 * @param due The date.
 * @param now The time of the device.
 * @param done Whether it no longer matters if it is past.
 * @return Such as `Today, 21:00`, `Overdue 27 Dec` or `Fri 1 Jan`.
 */
[[nodiscard]] std::string DateLabel(const Due& due, const Moment& now,
                                    bool done = false);

/** @brief Names a date so that it means the same on any day.
 * @param due The date.
 * @return Such as `Fri 1 Jan 2027, 21:00`.
 */
[[nodiscard]] std::string FullDate(const Due& due);

/** @brief Adds when a task reminds to the name of its date.
 * @param date The name of the date.
 * @param due The date.
 * @return Such as `Today, 21:00, reminds 1 hour before`; the name alone if it
 * reminds as usual.
 */
[[nodiscard]] std::string WithRemind(std::string date, const Due& due);

/** @brief Gets the reminders that a date can have.
 * @param due The date.
 * @param reminds Some reminders.
 * @return Those that do not need a time that it lacks.
 */
[[nodiscard]] Reminds RemindsFor(const Due& due, Reminds reminds);

/** @brief A minute of the world, wherever the device is. */
using Instant = std::chrono::sys_time<std::chrono::minutes>;

/** @brief Gets when a time comes where the device is.
 * @param day The day.
 * @param time The time; it may be before that day or after it.
 * @return That minute. One that is skipped when the clocks change is an hour
 * later.
 */
[[nodiscard]] Instant InstantOf(Day day, DayTime time);

/** @brief Gets the time of the device at some minute.
 * @param instant The minute.
 * @return Its day and time in the zone of the device.
 */
[[nodiscard]] Moment MomentOf(Instant instant);

/** @brief Finds when a task reminds.
 * @param due When it is due.
 * @return Instants in order, by the clock of the device; possibly none.
 */
[[nodiscard]] std::vector<Instant> RemindsAt(const Due& due);

/** @brief Names a day of this week or the next ones, such as `Fri 1 Jan`.
 * @param day The day.
 * @return Its short name in the language in use.
 */
[[nodiscard]] std::string ShortDay(Day day);

/** @brief Names a day in full, but for the year.
 * @param day The day.
 * @return Such as `Friday 1 January`.
 */
[[nodiscard]] std::string LongDay(Day day);

/** @brief Names a month.
 * @param day Any day of it.
 * @return Such as `December 2026`.
 */
[[nodiscard]] std::string MonthName(Day day);

/** @brief Names a day of the week in two letters.
 * @param index 0 for Monday to 6 for Sunday.
 * @return Such as `Mo`.
 */
[[nodiscard]] std::string WeekdayLetters(int index);

/** @brief Tells the day of the week.
 * @param day The day.
 * @return 0 for Monday to 6 for Sunday.
 */
[[nodiscard]] int WeekdayOf(Day day);

}  // namespace mandua
