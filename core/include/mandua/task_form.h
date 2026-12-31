#pragma once

#include <optional>
#include <string>
#include <vector>

#include "mandua/task_details.h"

namespace mandua {

/** @brief What is being typed in an open task, which every app shows in its own
 * way. It knows what is still to be written, and what somebody has to choose
 * because it changed meanwhile. */
class TaskForm {
 public:
  /** @brief The fields, as they are typed. */
  struct Fields {
    /** @brief The text of the task. */
    std::string text;
    /** @brief Its note. */
    std::string note;
    /** @brief The text of each step. */
    std::vector<std::string> steps;
    /** @brief The text of a new step. */
    std::string add;
  };

  /** @brief Begins with what a task says.
   * @param task The task.
   */
  explicit TaskForm(TaskDetails task = {});

  /** @brief The fields, for the app to change; it adds and removes no steps. */
  Fields fields;

  /** @brief Gets the task as it was last read. @return All of its parts. */
  [[nodiscard]] const TaskDetails& Seen() const { return seen_; }

  /** @brief Finds what is typed and not written.
   * @return The next change to write, if there is any.
   */
  [[nodiscard]] std::optional<DetailChange> Pending() const;

  /** @brief Shows the task as it is now, but in the fields that were changed.
   * @param now The task.
   */
  void Adopt(TaskDetails now);

  /** @brief Takes what came of writing a change, unless the task is gone.
   * @param change The change.
   * @param outcome What came of it.
   */
  void Take(const DetailChange& change, const DetailOutcome& outcome);

  /** @brief Forgets what is typed and not written. */
  void Reset();

  /** @brief Asks somebody to choose, before anything else is written.
   * @return The question, or nothing if there is none.
   */
  [[nodiscard]] std::optional<std::string> Question() const;

  /** @brief Answers the question.
   * @param mine Whether what was typed goes over what it says now.
   * @return The change to write, if there is any.
   */
  std::optional<DetailChange> Choose(bool mine);

 private:
  // Leaves a part as the task says.
  void Clean(const DetailChange& change);

  TaskDetails seen_;
  std::optional<DetailOutcome> conflict_;
};

}  // namespace mandua
