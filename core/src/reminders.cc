#include "mandua/reminders.h"

#include <algorithm>
#include <charconv>
#include <iterator>
#include <utility>

#include "mandua/files.h"
#include "mandua/language.h"

namespace mandua {
namespace {

// Those that are later than this were missed, and are told together.
constexpr std::chrono::minutes kFresh{30};
// Names of them in one notification.
constexpr std::size_t kNamed = 3;
constexpr char kGap = '\t';

struct Pending {
  DueTask task;
  Instant at;
};

// Takes what is before the next gap.
std::string_view Take(std::string_view& line) {
  const auto end = std::min(line.find(kGap), line.size());
  const auto part = line.substr(0, end);
  line.remove_prefix(std::min(end + 1, line.size()));
  return part;
}

template <typename Number>
Number TakeNumber(std::string_view& line) {
  const auto part = Take(line);
  Number number{};
  std::from_chars(part.data(), part.data() + part.size(), number);
  return number;
}

Instant TakeInstant(std::string_view& line) {
  return Instant(std::chrono::minutes(TakeNumber<long long>(line)));
}

std::string Written(Instant instant) {
  return std::to_string(instant.time_since_epoch().count());
}

std::string NameOf(const DueTask& one) {
  if (!one.task.title.empty()) return one.task.title;
  return one.id.substr(one.id.find_last_of('/') + 1);
}

Reminder TellOne(const DueTask& one, const Moment& now) {
  return {"", NameOf(one),
          DateLabel(*one.task.due, now, /*done=*/true) + " - " +
              one.id.substr(one.id.find_last_of('/') + 1),
          1};
}

Reminder TellMany(const std::vector<Pending>& all) {
  Reminder reminder{"", Trn(all.size(), "1 task is due", "{0} tasks are due"),
                    "", all.size()};
  for (std::size_t i = 0; i < std::min(all.size(), kNamed); ++i) {
    if (i > 0) reminder.body += ", ";
    reminder.body += NameOf(all[i].task);
  }
  if (all.size() > kNamed) reminder.body += "...";
  return reminder;
}

}  // namespace

Reminders::Reminders(Workspace& workspace)
    : workspace_(workspace),
      file_(workspace.Root() / ".mandua" / "reminders") {}

ReminderCheck Reminders::Check(Instant now) {
  State state = Load();
  if (!state.since) state.since = now;
  const Moment local = MomentOf(now);
  std::vector<Pending> pending;
  // One day of a repeated task may be told long before it.
  constexpr int always = 100 * 366;
  const auto agenda = workspace_.DueTasks(local.day, always);
  for (const auto* part : {&agenda.overdue, &agenda.today, &agenda.soon}) {
    for (const auto& one : *part) {
      for (const Instant at : RemindsAt(*one.task.due)) {
        pending.push_back({one, at});
      }
    }
  }

  ReminderCheck check;
  const auto wait = [&check](Instant until) {
    check.next = std::min(check.next.value_or(until), until);
  };
  // Finds the task that one is about; if its text changed, one of the note at
  // the same minute that was not known.
  const auto same = [](const One& one, const Pending& other) {
    return one.id == other.task.id && one.source == other.task.task.source;
  };
  std::vector<bool> known;
  known.reserve(pending.size());
  for (const Pending& one : pending) {
    known.push_back(std::any_of(state.told.begin(), state.told.end(),
                                [&](const One& other) {
                                  return other.at == one.at && same(other, one);
                                }));
  }
  const auto follow = [&](std::vector<One>& ones) {
    std::vector<const Pending*> tasks(ones.size(), nullptr);
    std::vector<bool> taken(pending.size(), false);
    for (const bool exactly : {true, false}) {
      for (std::size_t i = 0; i < ones.size(); ++i) {
        for (std::size_t j = 0; j < pending.size() && !tasks[i]; ++j) {
          if (taken[j] || ones[i].id != pending[j].task.id ||
              ones[i].at != pending[j].at ||
              (exactly ? !same(ones[i], pending[j]) : known[j])) {
            continue;
          }
          taken[j] = true;
          tasks[i] = &pending[j];
          ones[i].source = pending[j].task.task.source;
          ones[i].line = pending[j].task.task.line;
        }
      }
    }
    return std::pair(std::move(tasks), std::move(taken));
  };

  // What is on the screen goes when its tasks do.
  const auto before = state.shown;
  const auto shown = follow(state.shown).first;
  std::vector<One> left;
  for (std::size_t i = 0; i < shown.size(); ++i) {
    if (shown[i] != nullptr) left.push_back(std::move(state.shown[i]));
  }
  state.shown = std::move(left);
  for (const One& one : before) {
    const auto has = [&one](const One& other) {
      return other.tag == one.tag;
    };
    if (std::none_of(state.shown.begin(), state.shown.end(), has) &&
        std::find(check.remove.begin(), check.remove.end(), one.tag) ==
            check.remove.end()) {
      check.remove.push_back(one.tag);
    }
  }

  std::vector<Pending> fresh;
  std::vector<Pending> missed;
  // Those that had to wait, unless the task is another one by now.
  std::erase_if(state.waiting, [&](const One& one) {
    const auto found =
        std::find_if(pending.begin(), pending.end(), [&](const Pending& other) {
          return same(one, other) && one.at == other.at;
        });
    if (found == pending.end()) return true;
    if (one.until > now) {
      wait(one.until);
      return false;
    }
    (now - one.until > kFresh ? missed : fresh).push_back(*found);
    return true;
  });

  std::erase_if(state.told, [now](const One& one) {
    return one.at + 2 * kLate < now;
  });
  const auto told = follow(state.told).second;
  for (std::size_t i = 0; i < pending.size(); ++i) {
    const Instant at = pending[i].at;
    if (at > now) wait(at);
    if (told[i] || at > now || at < *state.since || now - at > kLate) continue;
    (now - at > kFresh ? missed : fresh).push_back(pending[i]);
    state.told.push_back(
        {pending[i].task.id, pending[i].task.task.source, 0, at});
  }

  // A task with several reminders is told once at a time, by the last of them.
  const auto about = [](const Pending& one) {
    return [&one](const Pending& other) {
      return other.task.id == one.task.id &&
             other.task.task.line == one.task.task.line;
    };
  };
  const auto once = [&about](std::vector<Pending>& all) {
    for (auto one = all.begin(); one != all.end();) {
      const bool again = std::any_of(one + 1, all.end(), about(*one));
      one = again ? all.erase(one) : one + 1;
    }
  };
  once(fresh);
  once(missed);
  std::erase_if(missed, [&](const Pending& one) {
    return std::any_of(fresh.begin(), fresh.end(), about(one));
  });
  // It takes the place of the one before.
  for (const auto* all : {&missed, &fresh}) {
    for (const Pending& one : *all) {
      std::vector<std::string> tags;
      std::erase_if(state.shown, [&](const One& old) {
        const bool same_task =
            old.id == one.task.id && old.line == one.task.task.line;
        if (same_task) tags.push_back(old.tag);
        return same_task;
      });
      for (auto& tag : tags) {
        if (std::none_of(state.shown.begin(), state.shown.end(),
                         [&tag](const One& other) {
                           return other.tag == tag;
                         })) {
          check.remove.push_back(std::move(tag));
        }
      }
    }
  }

  const auto show = [&](Reminder reminder, const std::vector<Pending>& tasks) {
    reminder.tag = std::to_string(++state.last);
    for (const Pending& one : tasks) {
      state.shown.push_back({one.task.id, one.task.task.source,
                             one.task.task.line, one.at, reminder.tag});
    }
    check.show.push_back(std::move(reminder));
  };
  for (const auto* all : {&missed, &fresh}) {
    const std::size_t alone = all == &missed ? 1 : kOneByOne;
    if (all->size() > alone) {
      show(TellMany(*all), *all);
      continue;
    }
    for (const Pending& one : *all) show(TellOne(one.task, local), {one});
  }
  Store(state);
  return check;
}

std::vector<std::string> Reminders::Stop() {
  const State state = Load();
  std::vector<std::string> tags;
  for (const One& one : state.shown) {
    if (tags.empty() || tags.back() != one.tag) tags.push_back(one.tag);
  }
  // Nothing of before, and nothing until it is checked again.
  State empty;
  empty.last = state.last;
  Store(empty);
  return tags;
}

bool Reminders::Done(std::string_view tag, Day today) {
  const auto task = Find(tag);
  if (!task) return false;
  TaskChange change;
  change.done = true;
  return workspace_
      .EditTask(task->id, task->task.line, task->task.source, change, today)
      .has_value();
}

void Reminders::Later(std::string_view tag, Instant now) {
  State state = Load();
  std::erase_if(state.shown, [&](const One& one) {
    if (one.tag != tag) return false;
    One waiting = one;
    waiting.until = now + kLater;
    state.waiting.push_back(std::move(waiting));
    return true;
  });
  Store(state);
}

std::optional<DueTask> Reminders::Find(std::string_view tag) const {
  std::optional<DueTask> found;
  for (const One& one : Load().shown) {
    if (one.tag != tag) continue;
    if (found) return std::nullopt;
    found.emplace();
    found->id = one.id;
    found->task.source = one.source;
    found->task.line = one.line;
  }
  return found;
}

Reminders::State Reminders::Load() const {
  State state;
  for (const auto& text : ReadLines(file_)) {
    std::string_view line = text;
    const auto kind = Take(line);
    if (kind == "since") {
      state.since = TakeInstant(line);
    } else if (kind == "last") {
      state.last = TakeNumber<unsigned>(line);
    } else {
      One one;
      one.at = TakeInstant(line);
      one.until = TakeInstant(line);
      one.tag = Take(line);
      one.line = TakeNumber<std::size_t>(line);
      one.id = Take(line);
      one.source = line;
      if (kind == "told") state.told.push_back(std::move(one));
      if (kind == "shown") state.shown.push_back(std::move(one));
      if (kind == "waiting") state.waiting.push_back(std::move(one));
    }
  }
  return state;
}

void Reminders::Store(const State& state) const {
  std::string text = "last\t" + std::to_string(state.last) + "\n";
  if (state.since) text += "since\t" + Written(*state.since) + "\n";
  const auto add = [&text](const char* kind, const std::vector<One>& ones) {
    for (const One& one : ones) {
      text += kind;
      for (const auto& part : {Written(one.at), Written(one.until), one.tag,
                               std::to_string(one.line), one.id, one.source}) {
        text += kGap + part;
      }
      text += '\n';
    }
  };
  add("told", state.told);
  add("shown", state.shown);
  add("waiting", state.waiting);
  WriteFileAtomically(file_, text);
}

}  // namespace mandua
