#pragma once

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/dates.h"
#include "mandua/task_details.h"
#include "mandua/tasks.h"
#include "mandua/workspace.h"

namespace mandua {

/** @brief Which tasks are shown. */
struct TaskScope {
  /** @brief Kinds of them. */
  enum class Kind {
    /** @brief A few of them, and the last notes. */
    kHome,
    /** @brief What is due, with the next days folded. */
    kToday,
    /** @brief Everything with a later date. */
    kUpcoming,
    /** @brief Those of a note, which may be a list. */
    kNote,
  };

  /** @brief Kind of scope. */
  Kind kind = Kind::kToday;
  /** @brief The note, if it is of one. */
  std::string id = {};

  /** @brief Compares two of them.
   * @param other The other one.
   * @return True if they show the same.
   */
  bool operator==(const TaskScope& other) const = default;
};

/** @brief A line of the sidebar of tasks. */
struct TaskEntry {
  /** @brief What it shows. */
  TaskScope scope;
  /** @brief Its name. */
  std::string name;
  /** @brief How many tasks there are to do. */
  std::size_t count = 0;
};

/** @brief A row of a view of tasks, or of the home. */
struct TaskRow {
  /** @brief What a row stands for. */
  enum class Kind {
    /** @brief Name of the rows below. */
    kHeading,
    /** @brief A task. */
    kTask,
    /** @brief Shows or hides the tasks of the next days. */
    kFold,
    /** @brief Says that there is nothing. */
    kRemark,
    /** @brief The tasks left out of the home, which are in *Today*. */
    kMore,
    /** @brief The note to go on with. */
    kContinue,
    /** @brief A note that changed lately. */
    kNote,
    /** @brief Finds any other note. */
    kFind,
  };

  /** @brief Kind of row. */
  Kind kind = Kind::kTask;
  /** @brief Main text. */
  std::string title;
  /** @brief The date or time of a task, how many there are in a fold, or how
   * long ago a note changed; the day, beside the heading of today at home. */
  std::string when = {};
  /** @brief Name of the list or the note of a task; empty if the view is of
   * it. Of a note, its folder. */
  std::string note = {};
  /** @brief How many steps of a task are done, such as `1/3`; empty without
   * any. */
  std::string steps = {};
  /** @brief Whether a task is in an ordinary note, and not in a list. */
  bool linked = false;
  /** @brief Whether a task is late, or a heading is of those that are. */
  bool overdue = false;
  /** @brief Whether a fold is open. */
  bool open = false;
  /** @brief The task, if it is one; of a note, only its identifier. */
  DueTask task = {};

  /** @brief Tells whether the row does something.
   * @return False for headings and remarks.
   */
  [[nodiscard]] bool Acts() const {
    return kind != Kind::kHeading && kind != Kind::kRemark;
  }
};

/** @brief The tasks of all notes, to act on them, and the home.
 *
 * It reads and writes files. Apps save what is being edited before, and bring
 * open notes up to date after.
 */
class TasksView {
 public:
  /** @brief Creates an empty view of today.
   * @param workspace Notes; must outlive the view.
   */
  explicit TasksView(Workspace& workspace) : workspace_(workspace) {}

  /** @brief Shows other tasks, forgetting what was ticked.
   * @param scope Which ones.
   * @param now The time of the device.
   * @throws std::runtime_error if notes cannot be read.
   */
  void Show(const TaskScope& scope, const Moment& now);

  /** @brief Tells which tasks are shown.
   * @return Their scope.
   */
  [[nodiscard]] const TaskScope& Scope() const { return scope_; }

  /** @brief Names what is shown.
   * @return Such as `Today`, or the name of a list.
   */
  [[nodiscard]] std::string Title() const;

  /** @brief Forgets what was ticked and what can be undone. */
  void Leave();

  /** @brief Reads the tasks again, keeping in sight those just ticked. A list
   * that is not there any more gives way to *Today*.
   * @param now The time of the device.
   * @throws std::runtime_error if notes cannot be read.
   */
  void Refresh(const Moment& now);

  /** @brief Gets what to show.
   * @return Rows from top to bottom.
   */
  [[nodiscard]] const std::vector<TaskRow>& Rows() const { return rows_; }

  /** @brief Gets what the sidebar has: *Today*, *Upcoming*, the Inbox, the
   * lists, and then the notes with tasks.
   * @return Its lines.
   */
  [[nodiscard]] const std::vector<TaskEntry>& Entries() const {
    return entries_;
  }

  /** @brief Counts what has to be done today.
   * @return Tasks of today and before that are not done.
   */
  [[nodiscard]] std::size_t Count() const { return count_; }

  /** @brief Shows or hides the tasks of the next days.
   * @param now The time of the device.
   */
  void Fold(const Moment& now);

  /** @brief Ticks a task, or unticks it. One that repeats goes to its next
   * date, and stays in sight as done with that date.
   * @param row Index of its row.
   * @param now The time of the device.
   * @return False if its line is not there any more; nothing was written.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  bool Tick(std::size_t row, const Moment& now);

  /** @brief Changes the date of a task.
   * @param row Index of its row.
   * @param due The new one; empty for none.
   * @param now The time of the device.
   * @return False if its line is not there any more; nothing was written.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  bool Move(std::size_t row, const std::optional<Due>& due, const Moment& now);

  /** @brief Tells whether a task can go to another list, being in one.
   * @param row Index of its row.
   * @return False for one that is in an ordinary note.
   */
  [[nodiscard]] bool CanFile(std::size_t row) const;

  /** @brief Moves a task to another list, with what is indented below it.
   * @param row Index of its row.
   * @param list Its note, which is made if needed.
   * @param now The time of the device.
   * @return False if its line is not there any more; nothing was written.
   * @throws std::runtime_error if a note cannot be read or written.
   */
  bool File(std::size_t row, std::string_view list, const Moment& now);

  /** @brief Deletes a task, with what is indented below it.
   * @param row Index of its row.
   * @param now The time of the device.
   * @return False if its line is not there any more; nothing was written.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  bool Delete(std::size_t row, const Moment& now);

  /** @brief Reads a task with what is below it, to open it in its place.
   * @param row Index of its row.
   * @return Its parts, or an empty optional if its line is not there any more.
   * @throws std::runtime_error if the note cannot be read.
   */
  [[nodiscard]] std::optional<TaskDetails> Open(std::size_t row) const;

  /** @brief Changes one part of an open task.
   * @param id Its note.
   * @param seen The task as it was shown.
   * @param change What to change.
   * @param now The time of the device.
   * @return What came of it.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  DetailOutcome Change(const std::string& id, const TaskDetails& seen,
                       const DetailChange& change, const Moment& now);

  /** @brief Reads an open task again.
   * @param id Its note.
   * @param seen The task as it was shown.
   * @return The task as it is now, or an empty optional if it is gone.
   * @throws std::runtime_error if the note cannot be read.
   */
  [[nodiscard]] std::optional<TaskDetails> Again(const std::string& id,
                                                 const TaskDetails& seen) const;

  /** @brief Finds the row of an open task.
   * @param id Its note.
   * @param task The task as it is now.
   * @return Index of its row, if it is in sight.
   */
  [[nodiscard]] std::optional<std::size_t> RowOf(const std::string& id,
                                                 const TaskDetails& task) const;

  /** @brief Tells where the task that was just added or moved is, if it is out
   * of sight.
   * @param now The time of the device.
   * @return Its list and its date, such as `Inbox · Fri 1 Jan`; empty if it is
   * in sight.
   */
  [[nodiscard]] std::string Whereabouts(const Moment& now) const;

  /** @brief Writes a new task in the list that is shown, or else the Inbox.
   *
   * In *Today*, and in an ordinary note, it is due today unless it says
   * otherwise.
   * @param text What to do, which may end with a date.
   * @param now The time of the device.
   * @return Its note.
   * @throws std::invalid_argument if there is no text.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  std::string Add(std::string_view text, const Moment& now);

  /** @brief Writes a new task in the Inbox, whatever is shown.
   * @param text What to do, which may end with a date.
   * @param now The time of the device.
   * @return Its note.
   * @throws std::invalid_argument if there is no text.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  std::string AddToInbox(std::string_view text, const Moment& now);

  /** @brief Takes back the last change made here.
   * @param now The time of the device.
   * @return False if there is none, or the line is not there any more.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  bool Undo(const Moment& now);

 private:
  // A line that was written.
  struct Written {
    std::string id;
    std::size_t line = 0;
    // As it was; empty if it is new.
    std::optional<std::string> before;
    std::string after;
    // All that was written instead, if the task went to another note.
    std::vector<Rewrite> moved = {};
    // The task, if it was deleted.
    std::optional<DeletedTask> deleted = std::nullopt;
  };

  // A task that was just done.
  struct Ticked {
    DueTask task;
    // When it comes again and what was written, if it repeats.
    std::optional<Due> next;
    Written change;
  };

  // The one that a row shows, if it was done here and repeats.
  const Ticked* Repeated(const DueTask& task) const;
  bool Revert(const Written& change);
  std::string AddTo(const std::string& id, std::string_view text,
                    const Moment& now, bool dated);
  bool Edit(std::size_t row, const TaskChange& change, const Moment& now);
  // How the date of a task is told.
  enum class When { kTime, kDay, kLabel };
  void AddTasks(const std::vector<DueTask>& tasks, When when,
                const Moment& now);
  void List(const Moment& now);
  void ListHome(const Agenda& agenda, const Moment& now);
  void ListUpcoming(const Agenda& agenda, const Moment& now);
  void ListNote(const Moment& now);
  void CountEntries(const Moment& now);

  Workspace& workspace_;
  TaskScope scope_;
  // Those to do, and those just ticked.
  std::vector<DueTask> tasks_;
  std::vector<Ticked> ticked_;
  std::vector<Written> changes_;
  std::vector<TaskRow> rows_;
  std::vector<TaskEntry> entries_;
  std::size_t count_ = 0;
  bool open_ = false;
};

/** @brief Tells how long ago something was, in few letters.
 * @param ago How long.
 * @param now The time of the device.
 * @return Such as `12 min`, `3 h`, `Yesterday`, `Fri` or `22 Dec`.
 */
[[nodiscard]] std::string AgeLabel(std::chrono::seconds ago, const Moment& now);

/** @brief Tells how long ago a file changed, in few letters.
 * @param changed Its date.
 * @param now The time of the device.
 * @return As the other one.
 */
[[nodiscard]] std::string AgeLabel(std::filesystem::file_time_type changed,
                                   const Moment& now);

}  // namespace mandua
