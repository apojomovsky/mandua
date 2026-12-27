#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/dates.h"
#include "mandua/tasks.h"
#include "mandua/workspace.h"

namespace mandua {

/** @brief A row of the *Today* view. */
struct TodayRow {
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
  };

  /** @brief Kind of row. */
  Kind kind = Kind::kTask;
  /** @brief Main text. */
  std::string title;
  /** @brief The date or time of a task, or how many there are in a fold. */
  std::string when = {};
  /** @brief Name of the note of a task, without its folder. */
  std::string note = {};
  /** @brief Whether a task is late. */
  bool overdue = false;
  /** @brief Whether a fold is open. */
  bool open = false;
  /** @brief The task, if it is one. */
  DueTask task = {};
};

/** @brief The *Today* view: what is due in all notes, to act on it.
 *
 * It reads and writes files. Apps save what is being edited before, and bring
 * open notes up to date after.
 */
class TodayView {
 public:
  /** @brief Creates an empty view.
   * @param workspace Notes; must outlive the view.
   */
  explicit TodayView(Workspace& workspace) : workspace_(workspace) {}

  /** @brief Forgets what was ticked and what can be undone. */
  void Leave();

  /** @brief Reads the tasks again, keeping in sight those just ticked.
   * @param now The time of the device.
   * @throws std::runtime_error if notes cannot be read.
   */
  void Refresh(const Moment& now);

  /** @brief Gets what to show.
   * @return Rows from top to bottom.
   */
  [[nodiscard]] const std::vector<TodayRow>& Rows() const { return rows_; }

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

  /** @brief Writes a new task.
   * @param note Note for tasks, which is made if needed.
   * @param text What to do, which may end with a date.
   * @param now The time of the device.
   * @throws std::invalid_argument if there is no text or the name of the note
   * is unusable.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  void Add(std::string_view note, std::string_view text, const Moment& now);

  /** @brief Takes back the last change made here.
   * @param now The time of the device.
   * @return False if there is none, or the line is not there any more.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  bool Undo(const Moment& now);

 private:
  // A line that was written.
  struct Change {
    std::string id;
    std::size_t line = 0;
    // As it was; empty if it is new.
    std::optional<std::string> before;
    std::string after;
  };

  // A task that was just done.
  struct Ticked {
    DueTask task;
    // When it comes again and what was written, if it repeats.
    std::optional<Due> next;
    Change change;
  };

  // The one that a row shows, if it was done here and repeats.
  const Ticked* Repeated(const DueTask& task) const;
  bool Revert(const Change& change);
  bool Edit(std::size_t row, const TaskChange& change, const Moment& now);
  void List(const Moment& now);

  Workspace& workspace_;
  Agenda agenda_;
  std::vector<Ticked> ticked_;
  std::vector<Change> changes_;
  std::vector<TodayRow> rows_;
  std::size_t count_ = 0;
  bool open_ = false;
};

}  // namespace mandua
