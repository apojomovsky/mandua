#include "mandua/task_details.h"

#include <algorithm>
#include <utility>

#include "mandua/live_view.h"
#include "mandua/tasks.h"

#include "task_lines.h"

namespace mandua {
namespace {

using markdown::LiveView;
using markdown::TextEdit;

// The line after another one, if there is any.
std::optional<Range> LineAfter(std::string_view source, Range line) {
  const auto next = source.find('\n', line.end);
  if (next == std::string_view::npos) return std::nullopt;
  return LineAt(source, next + 1);
}

// The end of the last line that is indented more than one, without the blank
// ones at the end.
std::size_t EndBelow(std::string_view source, Range line) {
  const auto indent = Indent(Part(source, line));
  std::size_t end = line.end;
  for (auto below = LineAfter(source, line); below;
       below = LineAfter(source, *below)) {
    const auto shown = Part(source, *below);
    if (IsBlank(shown)) continue;
    if (Indent(shown) <= indent) break;
    end = below->end;
  }
  return end;
}

std::string_view Trimmed(std::string_view text) {
  while (!text.empty() && (Blank(text.front()) || text.front() == '\n')) {
    text.remove_prefix(1);
  }
  while (!text.empty() && (Blank(text.back()) || text.back() == '\n')) {
    text.remove_suffix(1);
  }
  return text;
}

std::string OneLine(std::string_view text) {
  std::string line(Trimmed(text));
  std::erase(line, '\r');
  std::replace(line.begin(), line.end(), '\n', ' ');
  return line;
}

std::string_view BlanksOf(std::string_view line) {
  return line.substr(0, std::min(line.find_first_not_of(" \t"), line.size()));
}

// The line of a checkbox: what is before its text, its text, and the words of
// its date.
struct Words {
  Range text;
  std::string shown;
  std::string date;
  std::optional<Due> due;
};

Words WordsOf(std::string_view source, const LiveView& view, Range line) {
  Words words;
  const auto box = source.find('[', line.begin);
  words.text = {std::min(box + 4, line.end), line.end};
  const auto text = Part(source, words.text);
  const auto due =
      FindDue(TaskText(source, view, words.text.begin, words.text.end));
  if (!due) {
    words.shown = Trimmed(text);
    return words;
  }
  words.due = due->due;
  words.date = text.substr(due->begin, due->end - due->begin);
  words.shown = Trimmed(text.substr(0, due->begin));
  const auto after = Trimmed(text.substr(due->end));
  if (!words.shown.empty() && !after.empty()) words.shown += ' ';
  words.shown += after;
  return words;
}

// Where the parts of a task are.
struct Places {
  Range task;
  // Until the end of its last line.
  std::size_t end = 0;
  // From the first line that is not blank; empty, after the task, without one.
  Range note{};
  std::vector<Range> steps;
};

Places PlacesOf(std::string_view source, std::size_t begin,
                const std::vector<Task>& tasks) {
  Places places;
  places.task = LineAt(source, begin);
  places.end = EndBelow(source, places.task);
  std::vector<Range> below;
  std::size_t indent = std::string_view::npos;
  for (const auto& task : tasks) {
    if (task.begin <= begin || task.begin >= places.end) continue;
    below.push_back(LineAt(source, task.begin));
    indent = std::min(indent, Indent(task.source));
  }
  std::copy_if(below.begin(), below.end(), std::back_inserter(places.steps),
               [&](Range line) {
                 return Indent(Part(source, line)) == indent;
               });
  const std::size_t stop =
      places.steps.empty() ? places.end : places.steps.front().begin;
  places.note = {places.task.end, places.task.end};
  bool found = false;
  for (auto line = LineAfter(source, places.task);
       line && line->begin < stop && line->end <= places.end;
       line = LineAfter(source, *line)) {
    if (IsBlank(Part(source, *line))) continue;
    if (!std::exchange(found, true)) places.note.begin = line->begin;
    places.note.end = line->end;
  }
  return places;
}

// The blanks that all the lines of a text begin with.
std::string_view CommonBlanks(std::string_view text) {
  std::optional<std::string_view> common;
  for (std::optional<Range> line = LineAt(text, 0); line;
       line = LineAfter(text, *line)) {
    const auto shown = Part(text, *line);
    if (IsBlank(shown)) continue;
    const auto blanks = BlanksOf(shown);
    if (!common) common = blanks;
    const auto [one, other] = std::mismatch(common->begin(), common->end(),
                                            blanks.begin(), blanks.end());
    common = common->substr(
        0, static_cast<std::size_t>(std::distance(common->begin(), one)));
  }
  return common.value_or("");
}

// Lines without the blanks that they begin with, or with others instead.
std::string Shift(std::string_view text, std::size_t away,
                  std::string_view blanks, std::string_view end) {
  std::string lines;
  for (std::optional<Range> line = LineAt(text, 0); line;
       line = LineAfter(text, *line)) {
    if (line->begin > 0) lines += end;
    const auto shown = Part(text, *line);
    if (IsBlank(shown)) continue;
    lines += blanks;
    lines += shown.substr(away);
  }
  return lines;
}

// Whole lines, with one of the line ends beside them.
Range WholeLines(std::string_view source, Range lines) {
  const auto next = source.find('\n', lines.end);
  if (next != std::string_view::npos) return {lines.begin, next + 1};
  std::size_t begin = lines.begin;
  if (begin > 0) --begin;
  if (begin > 0 && source[begin - 1] == '\r') --begin;
  return {begin, lines.end};
}

// What a line of the note or a new step begins with.
std::string BlanksBelow(std::string_view source, const Places& places) {
  if (!places.steps.empty()) {
    return std::string(BlanksOf(Part(source, places.steps.back())));
  }
  if (places.note.begin < places.note.end) {
    return std::string(CommonBlanks(Part(source, places.note)));
  }
  const auto line = Part(source, places.task);
  std::string blanks(BlanksOf(line));
  blanks.append(line.find('[') - blanks.size(), ' ');
  return blanks;
}

// The task as it was seen, wherever it is now.
std::optional<std::size_t> Find(std::string_view source,
                                const std::vector<Task>& tasks,
                                std::size_t line, std::string_view text) {
  const Task* found = nullptr;
  const auto away = [line](const Task& task) {
    return task.line > line ? task.line - line : line - task.line;
  };
  for (const auto& task : tasks) {
    if (!source.substr(task.begin).starts_with(text)) continue;
    // The text ends where the lines of the task do.
    const Range first = LineAt(source, task.begin);
    const bool whole = text.find('\n') == std::string_view::npos
                           ? first.end == task.begin + text.size()
                           : true;
    if (whole && (!found || away(task) < away(*found))) found = &task;
  }
  return found ? std::optional(found->begin) : std::nullopt;
}

TextEdit Replace(Range range, std::string text) {
  const auto after = range.begin + text.size();
  return {range.begin, range.end, std::move(text), after, after};
}

TextEdit SetWords(std::string_view source, const LiveView& view, Range line,
                  std::string_view text) {
  const Words words = WordsOf(source, view, line);
  std::string changed = OneLine(text);
  if (changed.empty() || changed == words.shown) {
    return Replace({line.end, line.end}, "");
  }
  if (!words.date.empty()) changed += " " + words.date;
  return Replace(words.text, std::move(changed));
}

std::optional<TaskDetails> Read(std::string_view source,
                                const std::vector<Task>& tasks,
                                std::size_t begin) {
  const auto found =
      std::find_if(tasks.begin(), tasks.end(), [begin](const Task& task) {
        return task.begin == begin;
      });
  if (found == tasks.end()) return std::nullopt;
  const Places places = PlacesOf(source, found->begin, tasks);
  const LiveView view = markdown::ViewLive(source);
  TaskDetails details;
  details.line = found->line;
  details.source = source.substr(found->begin, places.end - found->begin);
  details.text = WordsOf(source, view, places.task).shown;
  const auto note = Part(source, places.note);
  details.note = Shift(note, CommonBlanks(note).size(), "", "\n");
  for (const Range step : places.steps) {
    const auto at =
        std::find_if(tasks.begin(), tasks.end(), [step](const Task& task) {
          return task.begin == step.begin;
        });
    const Words words = WordsOf(source, view, step);
    details.steps.push_back({words.shown, at->done, words.due});
  }
  if (!places.steps.empty()) {
    for (std::optional<Range> below = places.steps.front();
         below && below->end <= places.end; below = LineAfter(source, *below)) {
      const bool step = std::any_of(places.steps.begin(), places.steps.end(),
                                    [&below](Range one) {
                                      return one.begin == below->begin;
                                    });
      if (!step && !IsBlank(Part(source, *below))) details.more = true;
    }
  }
  return details;
}

std::optional<TextEdit> Write(std::string_view source, const Places& places,
                              std::string_view note, const DetailChange& change,
                              Day today) {
  using Kind = DetailChange::Kind;
  const LiveView view = markdown::ViewLive(source);
  const TextEdit none = Replace({places.task.end, places.task.end}, "");
  const std::string end =
      source.find("\r\n") != std::string_view::npos ? "\r\n" : "\n";
  switch (change.kind) {
    case Kind::kText:
      return SetWords(source, view, places.task, change.text);
    case Kind::kNote: {
      // Its first line may be indented on purpose.
      std::string_view text = change.text;
      while (!text.empty() && (Blank(text.back()) || text.back() == '\n')) {
        text.remove_suffix(1);
      }
      if (text == note) return none;
      const bool had = places.note.begin < places.note.end;
      if (text.empty()) return Replace(WholeLines(source, places.note), "");
      const auto blanks =
          had ? std::string(CommonBlanks(Part(source, places.note)))
              : BlanksBelow(source, places);
      return Replace(places.note,
                     (had ? "" : end) + Shift(text, 0, blanks, end));
    }
    case Kind::kStep: {
      if (change.step > places.steps.size()) return std::nullopt;
      const std::string text = OneLine(change.text);
      if (change.step == places.steps.size()) {
        if (text.empty()) return none;
        // With the same mark as the others, if it is no number.
        std::string mark = "- ";
        if (!places.steps.empty()) {
          const auto last = Part(source, places.steps.back());
          const auto from = BlanksOf(last).size();
          if (last[from] == '*' || last[from] == '+') mark[0] = last[from];
        }
        return Replace(
            {places.end, places.end},
            end + BlanksBelow(source, places) + mark + "[ ] " + text);
      }
      const Range step = places.steps[change.step];
      if (!text.empty()) return SetWords(source, view, step, text);
      return Replace(WholeLines(source, {step.begin, EndBelow(source, step)}),
                     "");
    }
    case Kind::kTick: {
      if (change.step >= places.steps.size()) return std::nullopt;
      auto tick = TickTask(source, places.steps[change.step].begin, today);
      if (!tick) return std::nullopt;
      return std::move(tick->edit);
    }
  }
  return std::nullopt;
}

}  // namespace

std::optional<TaskDetails> ReadDetails(std::string_view source,
                                       std::size_t line,
                                       std::string_view text) {
  const auto tasks = TasksIn(source);
  const auto begin = Find(source, tasks, line, text);
  if (!begin) return std::nullopt;
  return Read(source, tasks, *begin);
}

std::optional<TaskDetails> FindDetails(std::string_view source,
                                       std::size_t position) {
  return Read(source, TasksIn(source), LineAt(source, position).begin);
}

std::optional<TaskDetails> FindAgain(std::string_view source,
                                     const TaskDetails& seen) {
  const auto tasks = TasksIn(source);
  if (const auto begin = Find(source, tasks, seen.line, seen.source)) {
    return Read(source, tasks, *begin);
  }
  const auto lines = [](std::string_view text) {
    const Range first = LineAt(text, 0);
    return std::pair(Part(text, first), text.substr(first.end));
  };
  const auto [line, below] = lines(seen.source);
  if (const auto begin = Find(source, tasks, seen.line, line)) {
    return Read(source, tasks, *begin);
  }
  // The nearest one that has something of it.
  std::optional<TaskDetails> found;
  const auto away = [&seen](const TaskDetails& task) {
    return task.line > seen.line ? task.line - seen.line
                                 : seen.line - task.line;
  };
  for (const auto& task : tasks) {
    auto one = Read(source, tasks, task.begin);
    if (!one) continue;
    const bool same = one->text == seen.text ||
                      (!below.empty() && lines(one->source).second == below);
    if (same && (!found || away(*one) < away(*found))) found = std::move(one);
  }
  return found;
}

std::optional<DetailChange> Reapply(const TaskDetails& seen,
                                    const TaskDetails& now,
                                    const DetailChange& change) {
  using Kind = DetailChange::Kind;
  if (change.kind == Kind::kText) {
    return seen.text == now.text ? std::optional(change) : std::nullopt;
  }
  if (change.kind == Kind::kNote) {
    return seen.note == now.note ? std::optional(change) : std::nullopt;
  }
  DetailChange again = change;
  if (change.step >= seen.steps.size()) {
    again.step = now.steps.size();
    return again;
  }
  const TaskStep& step = seen.steps[change.step];
  if (change.step < now.steps.size() && now.steps[change.step] == step) {
    return again;
  }
  // Others may have come before it.
  const auto& steps = now.steps;
  if (std::count(steps.begin(), steps.end(), step) != 1) return std::nullopt;
  again.step = static_cast<std::size_t>(
      std::find(steps.begin(), steps.end(), step) - steps.begin());
  return again;
}

std::optional<DetailEdit> ChangeDetails(std::string_view source,
                                        const TaskDetails& seen,
                                        const DetailChange& change, Day today) {
  const auto tasks = TasksIn(source);
  const auto begin = Find(source, tasks, seen.line, seen.source);
  if (!begin) return std::nullopt;
  const Places places = PlacesOf(source, *begin, tasks);
  if (source.substr(*begin, places.end - *begin) != seen.source) {
    return std::nullopt;
  }
  auto edit = Write(source, places, seen.note, change, today);
  if (!edit) return std::nullopt;
  return DetailEdit{std::move(*edit), *begin};
}

}  // namespace mandua
