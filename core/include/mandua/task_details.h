#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/dates.h"
#include "mandua/format.h"

namespace mandua {

/** @brief A step of a task, which is a checkbox indented below it. */
struct TaskStep {
  /** @brief Its text as it is written, without the words of its date. */
  std::string text;
  /** @brief Whether it is done. */
  bool done = false;
  /** @brief When it is due, if it says so. */
  std::optional<Due> due = std::nullopt;

  /** @brief Compares two of them.
   * @param other The other one.
   * @return True if they say the same.
   */
  bool operator==(const TaskStep& other) const = default;
};

/** @brief A task with what is written below it, to change it in place. */
struct TaskDetails {
  /** @brief Its text as it is written, without the words of its date. */
  std::string text;
  /** @brief What is below it before its first step, without indentation. */
  std::string note;
  /** @brief Its steps, but not those of them. */
  std::vector<TaskStep> steps;
  /** @brief Whether there is something after the first step that is not a step,
   * which can only be seen in its note. */
  bool more = false;
  /** @brief Line number of the task, from 1. */
  std::size_t line = 0;
  /** @brief All of its lines as they are written, to know if they changed. */
  std::string source;
};

/** @brief A change of one part of a task. */
struct DetailChange {
  /** @brief What changes. */
  enum class Kind {
    /** @brief Its text. An empty one changes nothing. */
    kText,
    /** @brief Its note. An empty one takes it away. */
    kNote,
    /** @brief The text of a step. An empty one takes the step away, with what
     * is below it. After the last one, it is a new step. */
    kStep,
    /** @brief A step is ticked, or unticked. */
    kTick,
  };

  /** @brief What changes. */
  Kind kind = Kind::kText;
  /** @brief The new text. */
  std::string text = {};
  /** @brief Index of the step. */
  std::size_t step = 0;
};

/** @brief Reads a task with what is below it.
 * @param source Note contents.
 * @param line Line number where it was, from 1.
 * @param text The whole line as it was.
 * @return Its parts, or an empty optional if the line is not there.
 */
[[nodiscard]] std::optional<TaskDetails> ReadDetails(std::string_view source,
                                                     std::size_t line,
                                                     std::string_view text);

/** @brief Finds a task again after its note changed.
 * @param source Note contents.
 * @param seen The task as it was shown.
 * @return The task as it is now: the one with the same line, the same text or
 * the same lines below; an empty optional if there is none.
 */
[[nodiscard]] std::optional<TaskDetails> FindAgain(std::string_view source,
                                                   const TaskDetails& seen);

/** @brief Puts a change that was made on a task as it was, on what it is now.
 * @param seen The task as it was shown.
 * @param now The task as it is.
 * @param change The change.
 * @return The same change for `now`, or an empty optional if that very part
 * changed meanwhile.
 */
[[nodiscard]] std::optional<DetailChange> Reapply(const TaskDetails& seen,
                                                  const TaskDetails& now,
                                                  const DetailChange& change);

/** @brief What came of changing an open task. */
struct DetailOutcome {
  /** @brief What happened. */
  enum class Kind {
    /** @brief It says that now. */
    kWritten,
    /** @brief That part changed meanwhile, and nothing was written. */
    kConflict,
    /** @brief The task is not there any more, and nothing was written. */
    kGone,
  };

  /** @brief What happened. */
  Kind kind = Kind::kGone;
  /** @brief The task as it is now, unless it is gone. */
  TaskDetails task = {};
  /** @brief With a conflict, the change that would write it over `task`. */
  DetailChange change = {};
  /** @brief With a conflict, what that part says now; empty if nothing. */
  std::string other = {};
};

/** @brief What to write in a note for a change of a task. */
struct DetailEdit {
  /** @brief The change of its contents, always after `task`. */
  markdown::TextEdit edit;
  /** @brief Where the line of the task begins, before and after. */
  std::size_t task = 0;
};

/** @brief Reads the task in a place of a note.
 * @param source Note contents.
 * @param position Offset in the line of the task.
 * @return Its parts, or an empty optional if there is no task there.
 */
[[nodiscard]] std::optional<TaskDetails> FindDetails(std::string_view source,
                                                     std::size_t position);

/** @brief Changes one part of a task, and no other byte of its note.
 * @param source Note contents.
 * @param seen The task as it was shown.
 * @param change What to change.
 * @param today The day of the device, for a step that repeats.
 * @return Change to make, which may be none; an
 * empty optional if any line of the task is not as it was shown, or there is no
 * such step.
 */
[[nodiscard]] std::optional<DetailEdit> ChangeDetails(
    std::string_view source, const TaskDetails& seen,
    const DetailChange& change, Day today);

}  // namespace mandua
