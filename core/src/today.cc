#include "mandua/today.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "mandua/language.h"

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

}  // namespace

void TodayView::Leave() {
  ticked_.clear();
  changes_.clear();
  open_ = false;
}

void TodayView::Refresh(const Moment& now) {
  agenda_ = workspace_.DueTasks(now.day);
  count_ = agenda_.overdue.size() + agenda_.today.size();
  if (!ticked_.empty()) {
    std::vector<DueTask> all;
    for (auto* part : {&agenda_.overdue, &agenda_.today, &agenda_.soon}) {
      std::move(part->begin(), part->end(), std::back_inserter(all));
    }
    all.insert(all.end(), ticked_.begin(), ticked_.end());
    agenda_ = MakeAgenda(std::move(all), now.day);
  }
  List(now);
}

void TodayView::List(const Moment& now) {
  using Kind = TodayRow::Kind;
  rows_.clear();
  const auto add = [&](const std::vector<DueTask>& tasks, bool today) {
    for (const auto& one : tasks) {
      TodayRow row;
      row.title = one.task.title;
      row.note = one.id.substr(one.id.find_last_of('/') + 1);
      row.overdue = !one.task.done && one.task.due->day < now.day;
      if (!today) {
        // The heading says already that it is late.
        row.when = DateLabel(*one.task.due, now, /*done=*/true);
      } else if (one.task.due->time) {
        row.when = WriteTime(*one.task.due->time);
      }
      row.task = one;
      rows_.push_back(std::move(row));
    }
  };
  if (!agenda_.overdue.empty()) {
    rows_.push_back({Kind::kHeading, Tr("Overdue")});
    add(agenda_.overdue, false);
  }
  rows_.push_back({Kind::kHeading, Tr("Today")});
  add(agenda_.today, true);
  if (agenda_.today.empty()) {
    rows_.push_back({Kind::kRemark, Tr("Nothing is due today")});
  }
  if (agenda_.soon.empty()) return;
  TodayRow fold{Kind::kFold, Tr("Next {0} days", kSoonDays),
                std::to_string(agenda_.soon.size())};
  fold.open = open_;
  rows_.push_back(std::move(fold));
  if (open_) add(agenda_.soon, false);
}

void TodayView::Fold(const Moment& now) {
  open_ = !open_;
  List(now);
}

bool TodayView::Edit(std::size_t row, const TaskChange& change,
                     const Moment& now) {
  if (row >= rows_.size() || rows_[row].kind != TodayRow::Kind::kTask) {
    return false;
  }
  const DueTask task = rows_[row].task;
  std::erase_if(ticked_, [&](const DueTask& one) {
    return Same(one, task);
  });
  const auto changed =
      workspace_.EditTask(task.id, task.task.line, task.task.source, change);
  if (changed && changed->first != changed->second) {
    const auto before = LinesOf(changed->first);
    const auto after = LinesOf(changed->second);
    const std::size_t at = FirstChange(before, after);
    changes_.push_back(
        {task.id, at, std::string(before[at]), std::string(after[at])});
    for (auto& one : TasksIn(changed->second, /*dated=*/true)) {
      if (one.line == at + 1 && one.done) {
        ticked_.push_back({task.id, std::move(one)});
      }
    }
  }
  Refresh(now);
  return changed.has_value();
}

bool TodayView::Tick(std::size_t row, const Moment& now) {
  if (row >= rows_.size()) return false;
  TaskChange change;
  change.done = !rows_[row].task.task.done;
  return Edit(row, change, now);
}

bool TodayView::Move(std::size_t row, const std::optional<Due>& due,
                     const Moment& now) {
  TaskChange change;
  change.move = true;
  change.due = due;
  return Edit(row, change, now);
}

void TodayView::Add(std::string_view note, std::string_view text,
                    const Moment& now) {
  const auto line = workspace_.AddTask(note, text, now);
  const std::string id(note);
  const auto contents = workspace_.Read(id).value_or("");
  const auto lines = LinesOf(contents);
  // After the others, so the last one that is like it.
  for (std::size_t i = lines.size(); i-- > 0;) {
    if (!lines[i].starts_with(line)) continue;
    changes_.push_back({id, i, std::nullopt, std::string(lines[i])});
    break;
  }
  Refresh(now);
}

bool TodayView::Undo(const Moment& now) {
  if (changes_.empty()) return false;
  const Change change = std::move(changes_.back());
  changes_.pop_back();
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
      std::erase_if(ticked_, [&](const DueTask& one) {
        return one.id == change.id && one.task.source == change.after;
      });
      done = true;
    }
  }
  Refresh(now);
  return done;
}

}  // namespace mandua
