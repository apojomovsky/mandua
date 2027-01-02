#pragma once

#include <array>
#include <chrono>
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

/** @brief The hours to offer, from the morning to the evening. */
inline constexpr std::array<DayTime, 4> kUsualTimes = {
    std::chrono::hours(9), std::chrono::hours(13), std::chrono::hours(18),
    std::chrono::hours(21)};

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

/** @brief A reminder to choose. */
struct RemindChoice {
  /** @brief What it is called. */
  std::string label;
  /** @brief What it means. */
  Remind remind;
  /** @brief Whether it is chosen, maybe with others. */
  bool chosen = false;
};

/** @brief What the length of a reminder is counted in. */
enum class RemindUnit { kMinutes, kHours, kDays, kWeeks };

/** @brief Names a unit after a number.
 * @param unit The unit.
 * @return Such as `minutes`.
 */
[[nodiscard]] std::string UnitName(RemindUnit unit);

/** @brief A reminder that is being added. */
struct NewRemind {
  /** @brief What was typed as how many. */
  std::string count;
  /** @brief The unit that was chosen; see DatePicker::Unit(). */
  RemindUnit unit = RemindUnit::kMinutes;
};

/** @brief The state of the form that asks for a date, in any interface. */
class DatePicker {
 public:
  /** @brief Where the keyboard is. */
  enum class Part { kList, kCalendar, kTime, kRemind };

  /** @brief Opens it with the day of the task chosen, or today if it has none.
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

  /** @brief Changes the time to one of the usual ones, or takes it off if it is
   * that one already.
   * @param time Time to choose.
   */
  void ToggleTime(DayTime time);

  /** @brief Goes to the next usual time; past the ends there is none.
   * @param delta 1 for a later one, or -1.
   */
  void StepTime(int delta);

  /** @brief Gets the time that would be set, wherever it was typed.
   * @return The time, or an empty optional.
   */
  [[nodiscard]] std::optional<DayTime> ChosenTime() const;

  /** @brief Lists the reminders to offer, which depend on whether there is a
   * time. Those that the task had already are among them.
   * @return Choices, or none if there is no date.
   */
  [[nodiscard]] std::vector<RemindChoice> Reminders() const;

  /** @brief Chooses a reminder besides the others, or no longer; the last one,
   * which is `No`, takes all of them off.
   * @param index Its index in Reminders(); the one past them starts adding one.
   */
  void ToggleRemind(std::size_t index);

  /** @brief Gets the reminder that the keyboard is at.
   * @return Its index in Reminders(), or the one past them, which adds one.
   */
  [[nodiscard]] std::size_t RemindAt() const;

  /** @brief Goes to the next reminder, up to the ends, without choosing it.
   * @param delta 1 for the next one, or -1.
   */
  void StepRemind(int delta);

  /** @brief Asks for a reminder of any length. */
  void StartAdding();

  /** @brief Stops asking for it. */
  void StopAdding() { adding_.reset(); }

  /** @brief Gets the reminder that is being asked for.
   * @return It, or an empty optional if none is or there is no date.
   */
  [[nodiscard]] std::optional<NewRemind> Adding() const;

  /** @brief Changes how many of the unit it is.
   * @param text What was typed.
   */
  void SetCount(std::string_view text);

  /** @brief Changes how many by one, within what is possible.
   * @param delta 1 for one more, or -1.
   */
  void StepCount(int delta);

  /** @brief Gets the units that are possible.
   * @return All of them, or without a time those of whole days.
   */
  [[nodiscard]] std::vector<RemindUnit> Units() const;

  /** @brief Gets the unit of the reminder that is being added.
   * @return One of Units().
   */
  [[nodiscard]] RemindUnit Unit() const;

  /** @brief Changes the unit.
   * @param unit One of Units().
   */
  void SetUnit(RemindUnit unit);

  /** @brief Goes to the next unit, up to the ends.
   * @param delta 1 for a longer one, or -1.
   */
  void StepUnit(int delta);

  /** @brief Says what follows the unit.
   * @return `before`, and at what time if the task has none.
   */
  [[nodiscard]] std::string AddingHint() const;

  /** @brief Adds that reminder to the others, and chooses it.
   * @return False if what was typed is no number that is possible.
   */
  bool Add();

  /** @brief Says what accepting the form means, or why it means nothing.
   * @return Such as `Fri 1 Jan 2027, 21:00`.
   */
  [[nodiscard]] std::string Summary() const;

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

  /** @brief Chooses another row, around the ends. From the day of the task it
   * goes to the first one, or to the last one.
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
  // Changes when to remind, and keeps the day if nothing else was chosen.
  void SetReminds(Reminds chosen);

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
  // Whether it was changed after what the list says.
  bool time_last_ = false;
  // When to remind if there is a time, and if there is none.
  Reminds reminds_timed_;
  Reminds reminds_day_;
  std::size_t remind_at_ = 0;
  std::optional<NewRemind> adding_;
  // Those that were added, which stay there if they are taken off.
  Reminds added_;
};

}  // namespace mandua
