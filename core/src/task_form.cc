#include "mandua/task_form.h"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "mandua/language.h"

namespace mandua {

using Part = DetailChange::Kind;

TaskForm::TaskForm(TaskDetails task) : seen_(std::move(task)) {
  Reset();
}

void TaskForm::Reset() {
  conflict_.reset();
  fields = {seen_.text, seen_.note, {}, {}};
  for (const auto& step : seen_.steps) fields.steps.push_back(step.text);
}

std::optional<DetailChange> TaskForm::Pending() const {
  if (fields.text != seen_.text) return DetailChange{Part::kText, fields.text};
  if (fields.note != seen_.note) return DetailChange{Part::kNote, fields.note};
  for (std::size_t i = 0; i < seen_.steps.size(); ++i) {
    if (fields.steps[i] != seen_.steps[i].text) {
      return DetailChange{Part::kStep, fields.steps[i], i};
    }
  }
  if (!fields.add.empty()) {
    return DetailChange{Part::kStep, fields.add, seen_.steps.size()};
  }
  return std::nullopt;
}

void TaskForm::Adopt(TaskDetails now) {
  if (fields.text == seen_.text) fields.text = now.text;
  if (fields.note == seen_.note) fields.note = now.note;
  std::vector<std::string> steps;
  for (std::size_t i = 0; i < now.steps.size(); ++i) {
    const bool typed =
        i < seen_.steps.size() && fields.steps[i] != seen_.steps[i].text;
    steps.push_back(typed ? fields.steps[i] : now.steps[i].text);
  }
  fields.steps = std::move(steps);
  seen_ = std::move(now);
}

void TaskForm::Clean(const DetailChange& change) {
  switch (change.kind) {
    case Part::kText:
      fields.text = seen_.text;
      break;
    case Part::kNote:
      fields.note = seen_.note;
      break;
    case Part::kStep:
      if (change.step < seen_.steps.size()) {
        fields.steps[change.step] = seen_.steps[change.step].text;
      } else if (fields.add == change.text) {
        fields.add.clear();
      }
      break;
    case Part::kTick:
      break;
  }
}

void TaskForm::Take(const DetailChange& change, const DetailOutcome& outcome) {
  if (outcome.kind == DetailOutcome::Kind::kGone) return;
  if (outcome.kind == DetailOutcome::Kind::kConflict) {
    conflict_ = outcome;
    return Adopt(outcome.task);
  }
  Clean(change);
  const bool removed = change.kind == Part::kStep &&
                       change.step < seen_.steps.size() &&
                       outcome.task.steps.size() < seen_.steps.size();
  if (removed) {
    // What is typed in those after it stays with them.
    const auto at = static_cast<std::ptrdiff_t>(change.step);
    fields.steps.erase(fields.steps.begin() + at);
    seen_.steps.erase(seen_.steps.begin() + at);
  }
  Adopt(outcome.task);
}

std::optional<std::string> TaskForm::Question() const {
  if (!conflict_) return std::nullopt;
  if (conflict_->other.empty()) {
    return Tr("This was removed meanwhile, here or on another device.");
  }
  return Tr(
      "This changed meanwhile, here or on another device. Now it says: "
      "{0}",
      conflict_->other);
}

std::optional<DetailChange> TaskForm::Choose(bool mine) {
  if (!conflict_) return std::nullopt;
  DetailChange change = std::exchange(conflict_, std::nullopt)->change;
  Clean(change);
  if (!mine) return std::nullopt;
  // A step that is gone is written again as a new one.
  change.step = std::min(change.step, seen_.steps.size());
  return change;
}

}  // namespace mandua
