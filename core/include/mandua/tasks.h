#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/dates.h"
#include "mandua/format.h"
#include "mandua/live_view.h"
#include "mandua/repeat.h"

namespace mandua {

/** @brief The date words of a line of text. */
struct DueWords {
  /** @brief When it is due. */
  Due due;
  /** @brief Byte where the word `due:` begins. */
  std::size_t begin;
  /** @brief Just past the last of them, if they are together. */
  std::size_t end;
  /** @brief How it repeats, if it does. */
  std::optional<Repeat> repeat = std::nullopt;
};

/** @brief Finds the first date written in a text, such as `due:2027-01-01`.
 * @param text Text without line breaks.
 * @return The date, or an empty optional if there is none that exists.
 */
[[nodiscard]] std::optional<DueWords> FindDue(std::string_view text);

/** @brief Gets the text of a task without what cannot be its date.
 * @param source Note contents.
 * @param view How it looks.
 * @param begin Where the text of the task begins.
 * @param end Where it ends.
 * @return The text, of the same size, where code and links are blotted out.
 */
[[nodiscard]] std::string TaskText(std::string_view source,
                                   const markdown::LiveView& view,
                                   std::size_t begin, std::size_t end);

/** @brief The note with tasks that are in no other list, the Inbox. */
inline constexpr std::string_view kInbox = "Tasks";

/** @brief Tells whether a note is a list of tasks, where every checkbox is one.
 * @param id Note identifier.
 * @return True for the Inbox and the notes in the folder of its name.
 */
[[nodiscard]] bool IsTaskList(std::string_view id);

/** @brief Names a list of tasks.
 * @param id Its note.
 * @return Its name for people; of any other note, the one without its folder.
 */
[[nodiscard]] std::string TaskListName(std::string_view id);

/** @brief A line of a checklist. */
struct Task {
  /** @brief Line number, from 1. */
  std::size_t line = 0;
  /** @brief Byte where the line begins; unknown, and 0, for one of a list of
   * all notes. See EndOfTask. */
  std::size_t begin = 0;
  /** @brief Whether it is done. */
  bool done = false;
  /** @brief When it is due, if it says so. */
  std::optional<Due> due;
  /** @brief How it repeats, if it has a date and does. */
  std::optional<Repeat> repeat;
  /** @brief The whole line as it is written. */
  std::string source;
  /** @brief Its text, without marks nor the words of its date. */
  std::string title;
  /** @brief Whether it is a step of the one it is indented under. */
  bool step = false;
  /** @brief How many steps it has, without those of them. */
  std::size_t steps = 0;
  /** @brief How many of them are done. */
  std::size_t steps_done = 0;
};

/** @brief Lists the tasks of a note.
 * @param source Note contents.
 * @param dated Whether only those with a date are wanted, which is faster.
 * @return Tasks in order; none that is inside code.
 */
[[nodiscard]] std::vector<Task> TasksIn(std::string_view source,
                                        bool dated = false);

/** @brief Gives a date to the lines of a selection, or takes it away.
 *
 * Lines that are not tasks become so. Every other word stays as it is.
 * @param source Note contents.
 * @param begin Start of the selection.
 * @param end End of the selection; `begin` if there is only a cursor.
 * @param due The date; an empty optional takes it away.
 * @return Change to make, or an empty optional if there is none.
 */
[[nodiscard]] std::optional<markdown::TextEdit> SetDue(
    std::string_view source, std::size_t begin, std::size_t end,
    const std::optional<Due>& due);

/** @brief Finds the date of the task at a position.
 * @param source Note contents.
 * @param position Any position in its line.
 * @return Its date, or an empty optional.
 */
[[nodiscard]] std::optional<Due> DueAt(std::string_view source,
                                       std::size_t position);

/** @brief What ticking a task does. */
struct TaskTick {
  /** @brief Change to make. */
  markdown::TextEdit edit;
  /** @brief When it comes again, if it does; then it is still to do. */
  std::optional<Due> next;
};

/** @brief Ticks a task or unticks it. One that repeats moves to its next date.
 * @param source Note contents.
 * @param position Any position in its line.
 * @param today The day of the device.
 * @return Change to make, or an empty optional if it is not a task.
 */
[[nodiscard]] std::optional<TaskTick> TickTask(std::string_view source,
                                               std::size_t position, Day today);

/** @brief Says that a task was done and comes again.
 * @param next When.
 * @param now The time of the device.
 * @return Such as `Done. Next: Fri 1 Jan`.
 */
[[nodiscard]] std::string ComesAgain(const Due& next, const Moment& now);

/** @brief Words at the end of a task that say a date. */
struct TypedDue {
  /** @brief Byte of the note where they begin. */
  std::size_t begin;
  /** @brief Just past the last one. */
  std::size_t end;
  /** @brief What they mean. */
  Due due;
  /** @brief How it repeats, if they say so. */
  std::optional<Repeat> repeat = std::nullopt;

  /** @brief Compares two of them.
   * @param other The other one.
   * @return True if they are at the same place and mean the same.
   */
  bool operator==(const TypedDue& other) const = default;
};

/** @brief Says what words that were typed mean.
 * @param typed The words.
 * @param now The time of the device.
 * @return Such as `Fri 1 Jan, 21:00, every week`.
 */
[[nodiscard]] std::string TypedLabel(const TypedDue& typed, const Moment& now);

/** @brief Finds a date typed at the end of the task at a position.
 * @param source Note contents.
 * @param view How it looks.
 * @param position Any position in its line.
 * @param now The time of the device.
 * @return Its words, or an empty optional if there are none or it has a date.
 */
[[nodiscard]] std::optional<TypedDue> FindTypedDue(
    std::string_view source, const markdown::LiveView& view,
    std::size_t position, const Moment& now);

/** @brief Turns typed words into those that the apps understand.
 * @param typed Words found by FindTypedDue.
 * @return Change to make, with the cursor after them.
 */
[[nodiscard]] markdown::TextEdit WriteTypedDue(const TypedDue& typed);

/** @brief Follows what is typed in a note, to turn words into dates.
 *
 * Only words typed at the end of a task count, not those that were there or
 * were pasted, nor those that the user brought back by undoing.
 */
class DateTyping {
 public:
  /** @brief Notes that a letter was typed.
   * @param position Byte of the note after it.
   */
  void Type(std::size_t position) { typed_ = position; }

  /** @brief Follows a change of the note, whoever made it.
   * @param begin Byte where it was made.
   * @param removed Bytes that went away there.
   * @param added Bytes that came.
   */
  void Follow(std::size_t begin, std::size_t removed, std::size_t added);

  /** @brief Forgets what was typed, as when the note is another one. */
  void Forget() { typed_.reset(); }

  /** @brief Finds the date that was being typed.
   * @param source Note contents.
   * @param view How it looks.
   * @param now The time of the device.
   * @return Its words, or an empty optional.
   */
  [[nodiscard]] std::optional<TypedDue> Pending(std::string_view source,
                                                const markdown::LiveView& view,
                                                const Moment& now) const;

  /** @brief Turns the words into a date, and forgets them.
   * @param source Note contents.
   * @param typed What Pending gave for them.
   * @return Change to make.
   */
  markdown::TextEdit Convert(std::string_view source, const TypedDue& typed);

  /** @brief Notes that the user undid something.
   * @param source Note contents after that.
   */
  void Undo(std::string_view source);

 private:
  std::optional<std::size_t> typed_;
  // Line of the last words that became a date.
  std::string converted_;
  std::vector<std::string> left_alone_;
};

/** @brief What to change in a task that was shown elsewhere. */
struct TaskChange {
  /** @brief Whether it is done from now on, if that changes. One that repeats
   * is not: it moves to `due`, or else to its next date. */
  std::optional<bool> done;
  /** @brief Whether its date changes. */
  bool move = false;
  /** @brief The new date, if `move`; an empty one takes it away. */
  std::optional<Due> due;
};

/** @brief Changes a task, as long as its line is still there.
 * @param source Note contents.
 * @param line Line number where it was, from 1.
 * @param text The whole line as it was.
 * @param change What to change.
 * @param today The day of the device.
 * @return Change to make, or an empty optional if the line is not there.
 */
[[nodiscard]] std::optional<markdown::TextEdit> ChangeTask(
    std::string_view source, std::size_t line, std::string_view text,
    const TaskChange& change, Day today);

/** @brief Finds where a task is written, to go there.
 * @param source Note contents, which may have changed since it was read.
 * @param task The task.
 * @return Byte at the end of its line. If that is not there, of the line with
 * its number.
 */
[[nodiscard]] std::size_t EndOfTask(std::string_view source, const Task& task);

/** @brief Writes a new task after the others of a note.
 * @param source Note contents.
 * @param text What to do, which may end with a date.
 * @param now The time of the device.
 * @param dated Whether it is due today unless it says otherwise.
 * @return The new contents, or an empty optional if there is no text.
 */
[[nodiscard]] std::optional<std::string> AddTask(std::string_view source,
                                                 std::string_view text,
                                                 const Moment& now, bool dated);

/** @brief A note without a task, and one with it. */
struct TaskMove {
  /** @brief The contents of the note it was in. */
  std::string from;
  /** @brief The contents of the note it is in now. */
  std::string to;
};

/** @brief A task taken out of its note. */
struct TaskTaken {
  /** @brief What is left in the note. */
  std::string left;
  /** @brief The lines of the task, without their common indentation. */
  std::string lines;
};

/** @brief Takes a task out of its note, with what is indented below.
 * @param from Contents of its note.
 * @param line Line number where it was, from 1.
 * @param text The whole line as it was.
 * @return Both parts, or an empty optional if the line is not there.
 */
[[nodiscard]] std::optional<TaskTaken> TakeTask(std::string_view from,
                                                std::size_t line,
                                                std::string_view text);

/** @brief Moves a task to the end of another note, with what is indented below.
 * @param from Contents of its note.
 * @param line Line number where it was, from 1.
 * @param text The whole line as it was.
 * @param to Contents of the other note.
 * @return Both notes, or an empty optional if the line is not there.
 */
[[nodiscard]] std::optional<TaskMove> MoveTask(std::string_view from,
                                               std::size_t line,
                                               std::string_view text,
                                               std::string_view to);

/** @brief A task of some note that is not done. */
struct DueTask {
  /** @brief Its note. */
  std::string id;
  /** @brief The task, which has a date unless its note is a list. */
  Task task;
};

/** @brief How many days after today the agenda goes. */
inline constexpr int kSoonDays = 7;

/** @brief What is due, in the order it is shown. */
struct Agenda {
  /** @brief Before today, oldest first. */
  std::vector<DueTask> overdue;
  /** @brief Today, by time, and then those without one. */
  std::vector<DueTask> today;
  /** @brief The days after today. */
  std::vector<DueTask> soon;
};

/** @brief Sorts tasks into an agenda.
 * @param tasks Tasks; those without a date are left out.
 * @param today The day of the device.
 * @param ahead How many days after today to go.
 * @return Those until then.
 */
[[nodiscard]] Agenda MakeAgenda(std::vector<DueTask> tasks, Day today,
                                int ahead = kSoonDays);

}  // namespace mandua
