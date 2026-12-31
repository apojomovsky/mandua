#include "mandua/tasks_view.h"

#include <algorithm>
#include <filesystem>
#include <functional>
#include <iterator>
#include <map>
#include <utility>

#include "mandua/language.h"
#include "mandua/recent_notes.h"

namespace mandua {
namespace {

std::vector<std::string_view> LinesOf(std::string_view text) {
  std::vector<std::string_view> lines;
  for (std::size_t begin = 0;;) {
    const auto end = text.find('\n', begin);
    lines.push_back(text.substr(begin, end - begin));
    if (end == std::string_view::npos) return lines;
    begin = end + 1;
  }
}

// Index of the first line that differs; both have as many.
std::size_t FirstChange(const std::vector<std::string_view>& before,
                        const std::vector<std::string_view>& after) {
  const auto [one, other] =
      std::mismatch(before.begin(), before.end(), after.begin(), after.end());
  return static_cast<std::size_t>(one - before.begin());
}

bool Same(const DueTask& one, const DueTask& other) {
  return one.id == other.id && one.task.source == other.task.source &&
         one.task.line == other.task.line;
}

// Farther than any date.
constexpr int kAlways = 10000000;
// The home has a glimpse, whatever there is.
constexpr std::size_t kHomeOverdue = 3;
constexpr std::size_t kHomeTasks = 8;
constexpr std::size_t kHomeNext = 3;
constexpr std::size_t kHomeNotes = 8;
// Later than this, days are gathered by month.
constexpr int kNearDays = 14;

std::vector<DueTask> First(const std::vector<DueTask>& tasks,
                           std::size_t count) {
  count = std::min(count, tasks.size());
  return {tasks.begin(), tasks.begin() + static_cast<std::ptrdiff_t>(count)};
}

std::string FolderOf(std::string_view id) {
  const auto slash = id.find_last_of('/');
  return std::string(slash == std::string_view::npos ? ""
                                                     : id.substr(0, slash));
}

}  // namespace

void TasksView::Show(const TaskScope& scope, const Moment& now) {
  Leave();
  scope_ = scope;
  Refresh(now);
}

std::string TasksView::Title() const {
  switch (scope_.kind) {
    case TaskScope::Kind::kHome:
      return Tr("Home");
    case TaskScope::Kind::kToday:
      return Tr("Today");
    case TaskScope::Kind::kUpcoming:
      return Tr("Upcoming");
    case TaskScope::Kind::kNote:
      return TaskListName(scope_.id);
  }
  return {};
}

void TasksView::Leave() {
  ticked_.clear();
  changes_.clear();
  open_ = false;
}

void TasksView::Refresh(const Moment& now) {
  tasks_ = workspace_.Tasks();
  CountEntries(now);
  if (scope_.kind == TaskScope::Kind::kNote && scope_.id != kInbox &&
      IsTaskList(scope_.id) &&
      std::none_of(entries_.begin(), entries_.end(), [&](const auto& one) {
        return one.scope == scope_;
      })) {
    scope_ = {};
  }
  for (const auto& one : ticked_) tasks_.push_back(one.task);
  List(now);
}

void TasksView::CountEntries(const Moment& now) {
  std::map<std::string, std::size_t, std::less<>> counts;
  std::size_t later = 0;
  count_ = 0;
  for (const auto& one : tasks_) {
    ++counts[one.id];
    if (one.task.due) ++(one.task.due->day > now.day ? later : count_);
  }
  using Kind = TaskScope::Kind;
  entries_ = {{{Kind::kToday}, Tr("Today"), count_},
              {{Kind::kUpcoming}, Tr("Upcoming"), later}};
  const auto add = [&](const std::string& id) {
    entries_.push_back({{Kind::kNote, id}, TaskListName(id), counts[id]});
  };
  add(std::string(kInbox));
  for (const auto& id : workspace_.TaskLists()) add(id);
  for (const auto& [id, count] : counts) {
    if (!IsTaskList(id)) {
      entries_.push_back({{Kind::kNote, id}, TaskListName(id), count});
    }
  }
}

void TasksView::AddTasks(const std::vector<DueTask>& tasks, When when,
                         const Moment& now) {
  for (const auto& one : tasks) {
    const auto& due = one.task.due;
    TaskRow row;
    row.title = one.task.title;
    row.linked = !IsTaskList(one.id);
    if (one.task.steps > 0) {
      row.steps = std::to_string(one.task.steps_done) + "/" +
                  std::to_string(one.task.steps);
    }
    if (scope_.kind != TaskScope::Kind::kNote) row.note = TaskListName(one.id);
    row.overdue = !one.task.done && due && due->day < now.day;
    if (due && when == When::kTime) {
      if (due->time) row.when = WriteTime(*due->time);
    } else if (due) {
      // A heading may say already that it is late.
      row.when = DateLabel(*due, now, one.task.done || when == When::kDay);
    }
    if (const auto* done = Repeated(one)) {
      row.when = "→ " + DateLabel(*done->next, now);
    }
    row.task = one;
    rows_.push_back(std::move(row));
  }
}

void TasksView::List(const Moment& now) {
  using Kind = TaskRow::Kind;
  rows_.clear();
  if (scope_.kind == TaskScope::Kind::kNote) return ListNote(now);
  const bool today = scope_.kind == TaskScope::Kind::kToday;
  const Agenda agenda =
      MakeAgenda(tasks_, now.day, today ? kSoonDays : kAlways);
  if (scope_.kind == TaskScope::Kind::kHome) return ListHome(agenda, now);
  if (!today) return ListUpcoming(agenda, now);
  if (!agenda.overdue.empty()) {
    TaskRow late{Kind::kHeading, Tr("Overdue")};
    late.overdue = true;
    rows_.push_back(std::move(late));
    AddTasks(agenda.overdue, When::kDay, now);
  }
  rows_.push_back({Kind::kHeading, Tr("Today")});
  AddTasks(agenda.today, When::kTime, now);
  if (agenda.today.empty()) {
    rows_.push_back({Kind::kRemark, Tr("Nothing is due today")});
  }
  if (agenda.soon.empty()) return;
  TaskRow fold{Kind::kFold, Tr("Next {0} days", kSoonDays),
               std::to_string(agenda.soon.size())};
  fold.open = open_;
  rows_.push_back(std::move(fold));
  if (open_) AddTasks(agenda.soon, When::kDay, now);
}

void TasksView::ListHome(const Agenda& agenda, const Moment& now) {
  using Kind = TaskRow::Kind;
  const auto add_note = [&](Kind kind, const std::string& id) -> TaskRow& {
    TaskRow row;
    row.kind = kind;
    row.title = TaskListName(id);
    row.note = FolderOf(id);
    row.task.id = id;
    return rows_.emplace_back(std::move(row));
  };
  std::string last;
  for (const auto& id : RecentNotes(workspace_.Root())) {
    if (IsTaskList(id) || !workspace_.Read(id)) continue;
    add_note(Kind::kContinue, id);
    last = id;
    break;
  }

  rows_.push_back({Kind::kHeading, Tr("Today"), LongDay(now.day)});
  const auto overdue = First(agenda.overdue, kHomeOverdue);
  const auto today = First(agenda.today, kHomeTasks - overdue.size());
  AddTasks(overdue, When::kDay, now);
  AddTasks(today, When::kTime, now);
  const auto all = agenda.overdue.size() + agenda.today.size();
  if (all == 0) rows_.push_back({Kind::kRemark, Tr("Nothing is due today")});
  if (const auto more = all - overdue.size() - today.size(); more > 0) {
    rows_.push_back({Kind::kMore, Tr("{0} more", more)});
  }
  if (!agenda.soon.empty()) {
    rows_.push_back({Kind::kHeading, Tr("Coming up")});
    AddTasks(First(agenda.soon, kHomeNext), When::kDay, now);
  }

  bool named = false;
  std::size_t left = kHomeNotes;
  for (const auto& one : workspace_.LastChanged(kHomeNotes + 1)) {
    if (one.id == last || left == 0) continue;
    if (!named) rows_.push_back({Kind::kHeading, Tr("Recent notes")});
    named = true;
    --left;
    add_note(Kind::kNote, one.id).when = AgeLabel(one.modified, now);
  }
  if (named) rows_.push_back({Kind::kFind, Tr("Open another note...")});
}

void TasksView::ListUpcoming(const Agenda& agenda, const Moment& now) {
  using Kind = TaskRow::Kind;
  if (agenda.soon.empty()) {
    rows_.push_back({Kind::kRemark, Tr("Nothing is due later")});
  }
  for (std::size_t i = 0; i < agenda.soon.size();) {
    const Day day = agenda.soon[i].task.due->day;
    const bool near = DaysBetween(now.day, day) <= kNearDays;
    std::vector<DueTask> group;
    for (; i < agenda.soon.size(); ++i) {
      const Day other = agenda.soon[i].task.due->day;
      if (near ? other != day
               : other.year() != day.year() || other.month() != day.month()) {
        break;
      }
      // The month in which the near days end goes on under its own name.
      group.push_back(agenda.soon[i]);
    }
    rows_.push_back(
        {Kind::kHeading, near ? DateLabel({day}, now) : MonthName(day)});
    AddTasks(group, near ? When::kTime : When::kDay, now);
  }
}

void TasksView::ListNote(const Moment& now) {
  std::vector<DueTask> tasks;
  for (const auto& one : tasks_) {
    // One that was done and comes again is shown once, as done.
    const bool twice =
        !one.task.done &&
        std::any_of(ticked_.begin(), ticked_.end(), [&](const Ticked& done) {
          return done.next && done.task.id == one.id &&
                 done.change.after == one.task.source &&
                 done.task.task.line == one.task.line;
        });
    if (one.id == scope_.id && !twice) tasks.push_back(one);
  }
  std::stable_sort(tasks.begin(), tasks.end(),
                   [](const DueTask& one, const DueTask& other) {
                     return one.task.line < other.task.line;
                   });
  AddTasks(tasks, When::kLabel, now);
  if (tasks.empty()) {
    rows_.push_back({TaskRow::Kind::kRemark, Tr("Nothing to do here")});
  }
}

void TasksView::Fold(const Moment& now) {
  open_ = !open_;
  List(now);
}

bool TasksView::Edit(std::size_t row, const TaskChange& change,
                     const Moment& now) {
  if (row >= rows_.size() || rows_[row].kind != TaskRow::Kind::kTask) {
    return false;
  }
  const DueTask task = rows_[row].task;
  std::string source = task.task.source;
  if (const auto* done = Repeated(task)) source = done->change.after;
  std::erase_if(ticked_, [&](const Ticked& one) {
    return Same(one.task, task);
  });
  const auto changed =
      workspace_.EditTask(task.id, task.task.line, source, change, now.day);
  if (changed && changed->first != changed->second) {
    const auto before = LinesOf(changed->first);
    const auto after = LinesOf(changed->second);
    const std::size_t at = FirstChange(before, after);
    changes_.push_back(
        {task.id, at, std::string(before[at]), std::string(after[at])});
    for (auto& one : TasksIn(changed->second)) {
      if (one.line != at + 1) continue;
      if (one.done) {
        ticked_.push_back({{task.id, std::move(one)}, std::nullopt, {}});
      } else if (change.done == true && !change.move) {
        DueTask done = task;
        done.task.line = one.line;
        done.task.done = true;
        ticked_.push_back({std::move(done), one.due, changes_.back()});
      }
    }
  }
  Refresh(now);
  return changed.has_value();
}

bool TasksView::Tick(std::size_t row, const Moment& now) {
  if (row >= rows_.size()) return false;
  if (const auto* done = Repeated(rows_[row].task)) {
    // It comes back to the date it had.
    const Written change = done->change;
    std::erase_if(changes_, [&](const Written& one) {
      return one.id == change.id && one.line == change.line &&
             one.after == change.after;
    });
    const bool found = Revert(change);
    Refresh(now);
    return found;
  }
  TaskChange change;
  change.done = !rows_[row].task.task.done;
  return Edit(row, change, now);
}

bool TasksView::Move(std::size_t row, const std::optional<Due>& due,
                     const Moment& now) {
  TaskChange change;
  change.move = true;
  change.due = due;
  return Edit(row, change, now);
}

bool TasksView::CanFile(std::size_t row) const {
  return row < rows_.size() && rows_[row].kind == TaskRow::Kind::kTask &&
         !rows_[row].linked && !rows_[row].task.task.done;
}

bool TasksView::File(std::size_t row, std::string_view list,
                     const Moment& now) {
  if (!CanFile(row)) return false;
  const DueTask task = rows_[row].task;
  if (task.id == list) return true;
  auto moved =
      workspace_.MoveTask(task.id, task.task.line, task.task.source, list);
  if (moved) {
    Written change;
    change.moved = std::move(*moved);
    changes_.push_back(std::move(change));
    // Those below it have other numbers now.
    std::erase_if(ticked_, [&](const Ticked& one) {
      return one.task.id == task.id || one.task.id == list;
    });
    Refresh(now);
    return true;
  }
  Refresh(now);
  return false;
}

bool TasksView::Delete(std::size_t row, const Moment& now) {
  if (row >= rows_.size() || rows_[row].kind != TaskRow::Kind::kTask) {
    return false;
  }
  const DueTask task = rows_[row].task;
  std::string source = task.task.source;
  if (const auto* done = Repeated(task)) source = done->change.after;
  auto deleted = workspace_.DeleteTask(task.id, task.task.line, source);
  if (deleted) {
    Written change;
    change.deleted = std::move(*deleted);
    changes_.push_back(std::move(change));
    // Those below it have other numbers now.
    std::erase_if(ticked_, [&](const Ticked& one) {
      return one.task.id == task.id;
    });
  }
  Refresh(now);
  return deleted.has_value();
}

std::optional<TaskDetails> TasksView::Open(std::size_t row) const {
  if (row >= rows_.size() || rows_[row].kind != TaskRow::Kind::kTask) {
    return std::nullopt;
  }
  const DueTask& task = rows_[row].task;
  const auto* done = Repeated(task);
  const auto contents = workspace_.Read(task.id);
  if (!contents) return std::nullopt;
  return ReadDetails(*contents, task.task.line,
                     done ? done->change.after : task.task.source);
}

DetailOutcome TasksView::Change(const std::string& id, const TaskDetails& seen,
                                const DetailChange& change, const Moment& now) {
  auto [outcome, rewrite] = workspace_.ChangeDetails(id, seen, change, now.day);
  if (rewrite.before != rewrite.after) {
    // One that was just ticked is still in sight, with its new text.
    const auto first = [](std::string_view lines) {
      const auto end = lines.substr(0, lines.find('\n'));
      return end.ends_with('\r') ? end.substr(0, end.size() - 1) : end;
    };
    for (auto& one : ticked_) {
      if (one.next || one.task.id != id ||
          one.task.task.source != first(seen.source)) {
        continue;
      }
      for (auto& now_is : TasksIn(rewrite.after)) {
        if (now_is.line == outcome.task.line) one.task.task = std::move(now_is);
      }
    }
    Written written;
    written.moved.push_back(std::move(rewrite));
    changes_.push_back(std::move(written));
  }
  Refresh(now);
  return outcome;
}

std::optional<TaskDetails> TasksView::Again(const std::string& id,
                                            const TaskDetails& seen) const {
  const auto contents = workspace_.Read(id);
  return contents ? FindAgain(*contents, seen) : std::nullopt;
}

std::optional<std::size_t> TasksView::RowOf(const std::string& id,
                                            const TaskDetails& task) const {
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    const auto& row = rows_[i];
    if (row.kind == TaskRow::Kind::kTask && row.task.id == id &&
        row.task.task.line == task.line) {
      return i;
    }
  }
  return std::nullopt;
}

std::string TasksView::Whereabouts(const Moment& now) const {
  if (changes_.empty() || changes_.back().id.empty()) return "";
  const Written& last = changes_.back();
  for (const auto& row : rows_) {
    if (row.kind == TaskRow::Kind::kTask && row.task.id == last.id &&
        row.task.task.source == last.after) {
      return "";
    }
  }
  std::string where = TaskListName(last.id);
  if (const auto due = DueAt(last.after, 0)) {
    where += " · " + DateLabel(*due, now);
  }
  return where;
}

std::string TasksView::Add(std::string_view text, const Moment& now) {
  const bool here = scope_.kind == TaskScope::Kind::kNote;
  const std::string id = here ? scope_.id : std::string(kInbox);
  const bool dated =
      here ? !IsTaskList(id) : scope_.kind == TaskScope::Kind::kToday;
  return AddTo(id, text, now, dated);
}

std::string TasksView::AddToInbox(std::string_view text, const Moment& now) {
  return AddTo(std::string(kInbox), text, now, /*dated=*/false);
}

std::string TasksView::AddTo(const std::string& id, std::string_view text,
                             const Moment& now, bool dated) {
  const auto line = workspace_.AddTask(id, text, now, dated);
  const auto contents = workspace_.Read(id).value_or("");
  const auto lines = LinesOf(contents);
  // After the others, so the last one that is like it.
  for (std::size_t i = lines.size(); i-- > 0;) {
    if (!lines[i].starts_with(line)) continue;
    changes_.push_back({id, i, std::nullopt, std::string(lines[i])});
    break;
  }
  Refresh(now);
  return id;
}

bool TasksView::Undo(const Moment& now) {
  if (changes_.empty()) return false;
  const Written change = std::move(changes_.back());
  changes_.pop_back();
  const bool done = Revert(change);
  Refresh(now);
  return done;
}

const TasksView::Ticked* TasksView::Repeated(const DueTask& task) const {
  const auto found =
      std::find_if(ticked_.begin(), ticked_.end(), [&task](const Ticked& one) {
        return one.next && task.task.done && Same(one.task, task);
      });
  return found == ticked_.end() ? nullptr : &*found;
}

bool TasksView::Revert(const Written& change) {
  if (!change.moved.empty()) return workspace_.TakeBack(change.moved);
  if (change.deleted) {
    workspace_.RestoreTask(*change.deleted);
    return true;
  }
  const auto contents = workspace_.Read(change.id);
  bool done = false;
  if (contents) {
    const auto lines = LinesOf(*contents);
    // Others may have come before it meanwhile.
    std::optional<std::size_t> found;
    const auto away = [&](std::size_t i) {
      return i > change.line ? i - change.line : change.line - i;
    };
    for (std::size_t i = 0; i < lines.size(); ++i) {
      if (lines[i] == change.after && (!found || away(i) < away(*found))) {
        found = i;
      }
    }
    if (found) {
      const auto begin =
          static_cast<std::size_t>(lines[*found].data() - contents->data());
      std::size_t size = change.after.size();
      if (!change.before && begin + size < contents->size()) ++size;
      std::string edited = *contents;
      edited.replace(begin, size, change.before.value_or(""));
      workspace_.Save(change.id, *contents, edited);
      done = true;
    }
  }
  // Without its line it is not in sight either.
  std::erase_if(ticked_, [&](const Ticked& one) {
    return one.task.id == change.id &&
           (one.next ? one.change.after == change.after &&
                           one.change.line == change.line
                     : one.task.task.source == change.after);
  });
  return done;
}

std::string AgeLabel(std::chrono::seconds ago, const Moment& now) {
  using std::chrono::minutes;
  // A file from a clock that is ahead is as new as any.
  const auto spent =
      std::max(minutes(0), std::chrono::duration_cast<minutes>(ago));
  if (spent < minutes(1)) return Tr("Now");
  if (spent < minutes(60)) return Tr("{0} min", spent.count());
  // Midnights since then.
  const auto before = spent - now.time;
  const int days = before <= minutes(0)
                       ? 0
                       : static_cast<int>((before + minutes(24 * 60 - 1)) /
                                          minutes(24 * 60));
  if (days == 0) return Tr("{0} h", spent.count() / 60);
  if (days == 1) return Tr("Yesterday");
  const Day day = AddDays(now.day, -days);
  const std::string name = ShortDay(day);
  const auto space = name.find(' ');
  if (days < 7) return name.substr(0, space);
  std::string label = name.substr(space + 1);
  if (day.year() != now.day.year()) {
    label += " " + std::to_string(static_cast<int>(day.year()));
  }
  return label;
}

std::string AgeLabel(std::filesystem::file_time_type changed,
                     const Moment& now) {
  return AgeLabel(std::chrono::duration_cast<std::chrono::seconds>(
                      std::filesystem::file_time_type::clock::now() - changed),
                  now);
}

}  // namespace mandua
