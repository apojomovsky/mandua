#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/dates.h"

namespace mandua {

/** @brief A row to choose when a task is due. */
struct DateChoice {
  /** @brief What it is called. */
  std::string label;
  /** @brief The day it means, or the key for it; possibly empty. */
  std::string detail;
  /** @brief When that is; empty for no date. */
  std::optional<Due> due;
};

/** @brief Lists the dates to offer.
 * @param query What was typed; a date it says goes first.
 * @param now The time of the device.
 * @param before When the task is due until now.
 * @return Rows whose time, if any, was typed.
 */
[[nodiscard]] std::vector<DateChoice> DateChoices(
    std::string_view query, const Moment& now,
    const std::optional<Due>& before = std::nullopt);

/** @brief Reads what is in a field for a time only.
 * @param text Such as `21:00`, `9pm` or `21`.
 * @param now The time of the device.
 * @return The time, or an empty optional if it is not one.
 */
[[nodiscard]] std::optional<DayTime> ReadTimeField(std::string_view text,
                                                   const Moment& now);

/** @brief How many days a page of the calendar has. */
inline constexpr std::size_t kCalendarDays = 42;

/** @brief Gets the days of a page of the calendar.
 * @param month Any day of the month.
 * @return Six weeks from a Monday, which hold the whole month.
 */
[[nodiscard]] std::array<Day, kCalendarDays> CalendarPage(Day month);

/** @brief What was chosen for a task. */
struct DateAnswer {
  /** @brief When it is due from now on; empty for no date. */
  std::optional<Due> due;
};

/** @brief The state of the form that asks for a date, in any interface. */
class DatePicker {
 public:
  /** @brief Where the keyboard is. */
  enum class Part { kList, kCalendar, kTime };

  /** @brief Opens it with today chosen.
   * @param now The time of the device.
   * @param before When the task is due until now, whose time is kept.
   */
  explicit DatePicker(const Moment& now,
                      const std::optional<Due>& before = std::nullopt);

  /** @brief Lists what matches a text.
   * @param query Contents of the field.
   */
  void SetQuery(std::string_view query);

  /** @brief Changes the time. If nothing else was chosen, the task keeps its
   * day.
   * @param text Contents of its field; empty for none.
   */
  void SetTime(std::string_view text);

  /** @brief Gets the contents of the field for the time.
   * @return Text, possibly empty.
   */
  [[nodiscard]] const std::string& Time() const { return time_; }

  /** @brief Tells whether that text can be used.
   * @return False if it is not a time.
   */
  [[nodiscard]] bool TimeIsValid() const;

  /** @brief Gets the rows of the list.
   * @return Rows, possibly none.
   */
  [[nodiscard]] const std::vector<DateChoice>& Choices() const {
    return choices_;
  }

  /** @brief Gets the chosen row.
   * @return Its index.
   */
  [[nodiscard]] std::size_t Selected() const { return selected_; }

  /** @brief Tells whether that row is the answer.
   * @return False if the day comes from the calendar or from the task.
   */
  [[nodiscard]] bool Listed() const { return !picked_; }

  /** @brief Chooses a row.
   * @param index Its index.
   */
  void Select(std::size_t index);

  /** @brief Chooses another row, around the ends.
   * @param delta Rows to move.
   */
  void Step(int delta);

  /** @brief Gets where the keyboard is.
   * @return Part of the form.
   */
  [[nodiscard]] Part Where() const { return part_; }

  /** @brief Moves the keyboard.
   * @param part New part.
   */
  void GoTo(Part part);

  /** @brief Gets the day to highlight.
   * @return Day, or an empty optional if no date is chosen.
   */
  [[nodiscard]] std::optional<Day> Chosen() const;

  /** @brief Chooses a day of the calendar.
   * @param day The day.
   */
  void Pick(Day day);

  /** @brief Chooses a day near the chosen one.
   * @param days Days to move.
   */
  void MoveDay(int days);

  /** @brief Turns the pages of the calendar.
   * @param months Months to move.
   */
  void MoveMonth(int months);

  /** @brief Gets the month on the page.
   * @return A day of it.
   */
  [[nodiscard]] Day Month() const { return month_; }

  /** @brief Gets the day that is today.
   * @return The day.
   */
  [[nodiscard]] Day Today() const { return now_.day; }

  /** @brief Gets what accepting the form means.
   * @return Answer, or an empty optional while it means nothing.
   */
  [[nodiscard]] std::optional<DateAnswer> Answer() const;

 private:
  Moment now_;
  std::optional<Due> before_;
  std::vector<DateChoice> choices_;
  std::size_t selected_ = 0;
  Part part_ = Part::kList;
  // Whether the day comes from the calendar and not from the list.
  bool picked_ = false;
  // Whether the user chose anything.
  bool settled_ = false;
  Day day_;
  Day month_;
  std::string time_;
};

}  // namespace mandua
