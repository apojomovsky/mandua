#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "mandua/dates.h"

namespace mandua {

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

/** @brief Reads a word such as `every:2weeks`, `every:month:31` or
 * `after:3days`.
 * @param word The whole word.
 * @return What it says, or an empty optional if it is something else.
 */
[[nodiscard]] std::optional<Repeat> ReadRepeat(std::string_view word);

/** @brief Writes it as ReadRepeat takes it.
 * @param repeat How it repeats.
 * @return The word.
 */
[[nodiscard]] std::string WriteRepeat(const Repeat& repeat);

/** @brief Names it for people.
 * @param repeat How it repeats.
 * @return Such as `every 2 weeks` or `3 days after it is done`.
 */
[[nodiscard]] std::string RepeatName(const Repeat& repeat);

/** @brief Adds how a task repeats to the name of its date.
 * @param date The name of the date.
 * @param repeat How it repeats, if it does.
 * @return Such as `Fri 1 Jan, every month`.
 */
[[nodiscard]] std::string WithRepeat(std::string date,
                                     const std::optional<Repeat>& repeat);

/** @brief When a task comes again. */
struct NextDue {
  /** @brief The date. */
  Due due;
  /** @brief How it repeats from then on. */
  Repeat repeat;
};

/** @brief Finds when a task that is done today comes again.
 * @param due When it was due.
 * @param repeat How it repeats.
 * @param today The day of the device.
 * @return The first date after `due` that is not past, or an empty optional
 * if there is no such day in the calendar.
 */
[[nodiscard]] std::optional<NextDue> NextAfter(const Due& due,
                                               const Repeat& repeat, Day today);

}  // namespace mandua
