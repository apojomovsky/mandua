#include "mandua/tasks.h"

#include <algorithm>
#include <tuple>
#include <utility>

#include "mandua/language.h"
#include "mandua/live_view.h"
#include "mandua/markdown.h"

namespace mandua {
namespace {

using markdown::Glyph;
using markdown::LiveView;
using markdown::Look;
using markdown::TextEdit;

constexpr std::string_view kDue = "due:";
constexpr std::string_view kAt = "at:";

bool Blank(char c) {
  return c == ' ' || c == '\t' || c == '\r';
}

struct Range {
  std::size_t begin;
  std::size_t end;
};

// The line around a position, without its line end.
Range LineAt(std::string_view source, std::size_t position) {
  const auto before =
      position == 0 ? std::string_view::npos : source.rfind('\n', position - 1);
  const auto begin = before == std::string_view::npos ? 0 : before + 1;
  auto end = std::min(source.find('\n', position), source.size());
  if (end > begin && source[end - 1] == '\r') --end;
  return {begin, end};
}

// The next word from a place, empty at the end.
Range WordFrom(std::string_view text, std::size_t at) {
  while (at < text.size() && Blank(text[at])) ++at;
  std::size_t end = at;
  while (end < text.size() && !Blank(text[end])) ++end;
  return {at, end};
}

std::string_view Part(std::string_view text, Range range) {
  return text.substr(range.begin, range.end - range.begin);
}

std::string WordsFor(const Due& due,
                     const std::optional<Repeat>& repeat = std::nullopt) {
  std::string words = std::string(kDue) + WriteDay(due.day);
  if (due.time) words += " " + std::string(kAt) + WriteTime(*due.time);
  if (!due.reminds.empty()) words += " " + WriteReminds(due.reminds);
  if (repeat) words += " " + WriteRepeat(*repeat);
  return words;
}

// The box of a task that begins in a line.
const Glyph* BoxIn(const LiveView& view, Range line) {
  const auto found = std::find_if(
      view.glyphs.begin(), view.glyphs.end(), [line](const Glyph& glyph) {
        return glyph.kind == Glyph::Kind::kTask && glyph.begin >= line.begin &&
               glyph.begin < line.end;
      });
  return found == view.glyphs.end() ? nullptr : &*found;
}

// Where the text of a task begins.
std::size_t TextOf(const Glyph& box, Range line) {
  return std::min(box.end + 1, line.end);
}

// Where the time that goes with a date is, wherever it is written.
std::optional<Range> FindTime(std::string_view text) {
  for (Range word = WordFrom(text, 0); word.begin < word.end;
       word = WordFrom(text, word.end)) {
    const auto part = Part(text, word);
    if (part.starts_with(kAt) && ReadTime(part.substr(kAt.size()))) return word;
  }
  return std::nullopt;
}

std::optional<Range> FindDay(std::string_view text) {
  for (Range word = WordFrom(text, 0); word.begin < word.end;
       word = WordFrom(text, word.end)) {
    const auto part = Part(text, word);
    if (part.starts_with(kDue) && ReadDay(part.substr(kDue.size()))) {
      return word;
    }
  }
  return std::nullopt;
}

std::optional<Range> FindRepeat(std::string_view text) {
  for (Range word = WordFrom(text, 0); word.begin < word.end;
       word = WordFrom(text, word.end)) {
    if (ReadRepeat(Part(text, word))) return word;
  }
  return std::nullopt;
}

std::optional<Range> FindRemind(std::string_view text) {
  for (Range word = WordFrom(text, 0); word.begin < word.end;
       word = WordFrom(text, word.end)) {
    if (!ReadReminds(Part(text, word)).empty()) return word;
  }
  return std::nullopt;
}

// The text of a task while its date changes. `shown` is the same text without
// code, where words are looked for, and `cursor` a place in it.
struct Dated {
  std::string text;
  std::string shown;
  std::size_t cursor = 0;

  void Replace(Range range, std::string_view with) {
    text.replace(range.begin, range.end - range.begin, with);
    shown.replace(range.begin, range.end - range.begin, with);
    if (cursor >= range.end) {
      cursor += with.size() - (range.end - range.begin);
    } else {
      cursor = std::min(cursor, range.begin);
    }
  }

  // Takes a word away with the blanks before it, or after it at the beginning.
  void Remove(Range word) {
    while (word.begin > 0 && Blank(text[word.begin - 1])) --word.begin;
    if (word.begin == 0) {
      while (word.end < text.size() && Blank(text[word.end])) ++word.end;
    }
    Replace(word, "");
  }

  // Writes again how it repeats, if it says so.
  void Repeats(const Repeat& repeat) {
    if (const auto word = FindRepeat(shown)) {
      Replace(*word, WriteRepeat(repeat));
    }
  }

  // Forgets the day of the month it was meant for, as it goes to another one.
  void Unbind(Day day) {
    const auto word = FindRepeat(shown);
    const auto words = FindDue(shown);
    if (!word || !words || words->due.day == day) return;
    auto repeat = *ReadRepeat(Part(shown, *word));
    if (std::exchange(repeat.day, std::nullopt)) Repeats(repeat);
  }

  void Date(const std::optional<Due>& due) {
    if (due) Unbind(due->day);
    // One that says nothing stays, unless the new date gives it a meaning.
    const auto words = FindDue(shown);
    if ((words && !words->due.reminds.empty()) || due) {
      if (const auto remind = FindRemind(shown)) Remove(*remind);
    }
    if (const auto time = FindTime(shown); time && FindDay(shown)) {
      Remove(*time);
    }
    const auto day = FindDay(shown);
    if (day && due) return Replace(*day, WordsFor(*due));
    if (day) return Remove(*day);
    if (!due) return;
    std::size_t end = text.size();
    while (end > 0 && Blank(text[end - 1])) --end;
    const std::size_t before = cursor;
    Replace({end, text.size()}, " " + WordsFor(*due));
    // At the end it goes after the date, so that a new line leaves that here.
    cursor = before >= end && end > 0 ? text.size() : std::min(before, end);
  }
};

// The text of a task as somebody reads it.
std::string TitleOf(const std::string& text) {
  std::string title;
  const auto add = [&title](
                       const auto& self,
                       const std::vector<markdown::Block>& blocks) -> void {
    for (const auto& block : blocks) {
      for (const auto& span : block.spans) {
        title += span.line_break ? " " : span.text;
      }
      self(self, block.children);
    }
  };
  add(add, markdown::Parse("- [ ] " + text));
  while (!title.empty() && Blank(title.back())) title.pop_back();
  return title;
}

// How far a line is indented, in columns.
std::size_t Indent(std::string_view line) {
  std::size_t columns = 0;
  for (const char c : line) {
    if (c == '\t') {
      columns += 4 - columns % 4;
    } else if (c == ' ') {
      ++columns;
    } else {
      break;
    }
  }
  return columns;
}

bool IsBlank(std::string_view line) {
  return std::all_of(line.begin(), line.end(), Blank);
}

// A task shown elsewhere: the nearest line like it, if there is any.
std::optional<Task> FindTask(std::string_view source, std::size_t line,
                             std::string_view text) {
  const auto distance = [line](const Task& task) {
    return task.line > line ? task.line - line : line - task.line;
  };
  std::optional<Task> found;
  for (auto& task : TasksIn(source)) {
    if (task.source != text) continue;
    if (!found || distance(task) < distance(*found)) found = std::move(task);
  }
  return found;
}

// Adds lines at the end of a note, which use a plain line end.
std::string Append(std::string_view source, std::string_view lines) {
  const bool carriage = source.find("\r\n") != std::string_view::npos;
  const std::string end = carriage ? "\r\n" : "\n";
  std::string contents(source);
  while (!contents.empty() &&
         (contents.back() == '\n' || Blank(contents.back()))) {
    contents.pop_back();
  }
  if (!contents.empty()) {
    // After other tasks, or what is below one, it is one more of the same list.
    const LiveView view = markdown::ViewLive(contents);
    const Range last = LineAt(contents, contents.size());
    const bool listed = BoxIn(view, last) || Indent(Part(contents, last)) >= 2;
    contents += listed ? end : end + end;
  }
  for (const char c : lines) c == '\n' ? contents += end : contents += c;
  return contents + end;
}

}  // namespace

bool IsTaskList(std::string_view id) {
  return id == kInbox ||
         (id.starts_with(kInbox) && id.substr(kInbox.size()).starts_with('/'));
}

std::string TaskListName(std::string_view id) {
  if (id == kInbox) return Tr("Inbox");
  if (IsTaskList(id)) return std::string(id.substr(kInbox.size() + 1));
  return std::string(id.substr(id.find_last_of('/') + 1));
}

std::optional<DueWords> FindDue(std::string_view text) {
  const auto day = FindDay(text);
  if (!day) return std::nullopt;
  DueWords words{
      {*ReadDay(Part(text, *day).substr(kDue.size()))}, day->begin, day->end};
  if (const auto time = FindTime(text)) {
    words.due.time = ReadTime(Part(text, *time).substr(kAt.size()));
  }
  const auto remind = FindRemind(text);
  if (remind) {
    words.due.reminds = RemindsFor(words.due, ReadReminds(Part(text, *remind)));
  }
  const auto repeat = FindRepeat(text);
  if (repeat) words.repeat = ReadRepeat(Part(text, *repeat));
  // The words that follow it, in any order.
  for (Range word = WordFrom(text, words.end); word.begin < word.end;
       word = WordFrom(text, word.end)) {
    const auto is = [word](const std::optional<Range>& other) {
      return other && other->begin == word.begin;
    };
    if (!is(FindTime(text)) && !is(repeat) &&
        !(!words.due.reminds.empty() && is(remind))) {
      break;
    }
    words.end = word.end;
  }
  return words;
}

std::string TaskText(std::string_view source, const LiveView& view,
                     std::size_t begin, std::size_t end) {
  std::string text(source.substr(begin, end - begin));
  for (std::size_t i = 0; i < text.size(); ++i) {
    const auto& byte = view.bytes[begin + i];
    if (byte.look == Look::kCode || byte.look == Look::kCodeBlock ||
        byte.link) {
      text[i] = '`';
    }
  }
  return text;
}

std::vector<Task> TasksIn(std::string_view source, bool dated) {
  std::vector<Task> tasks;
  // Reading Markdown takes much longer than this.
  if (dated && source.find(kDue) == std::string_view::npos) return tasks;
  const LiveView view = markdown::ViewLive(source);
  std::size_t line = 1;
  std::size_t counted = 0;
  // Where the last task that is no step is, to know what is under it.
  std::optional<Range> parent;
  const auto is_step = [&](Range whole) {
    if (!parent) return false;
    const auto indent = Indent(Part(source, *parent));
    for (std::size_t at = parent->end; at < whole.end;) {
      const auto next = source.find('\n', at);
      if (next == std::string_view::npos) return false;
      const Range below = LineAt(source, next + 1);
      const auto shown = Part(source, below);
      if (!IsBlank(shown) && Indent(shown) <= indent) return false;
      if (below.begin == whole.begin) return true;
      parent->end = at = below.end;
    }
    return false;
  };
  for (const Glyph& glyph : view.glyphs) {
    if (glyph.kind != Glyph::Kind::kTask) continue;
    line += static_cast<std::size_t>(std::count(
        source.begin() + static_cast<std::ptrdiff_t>(counted),
        source.begin() + static_cast<std::ptrdiff_t>(glyph.begin), '\n'));
    counted = glyph.begin;
    const Range whole = LineAt(source, glyph.begin);
    const bool step = is_step(whole);
    if (!step) parent = whole;
    const Range text{TextOf(glyph, whole), whole.end};
    Dated parts{std::string(Part(source, text)),
                TaskText(source, view, text.begin, text.end)};
    const auto words = FindDue(parts.shown);
    if (dated && !words) continue;
    parts.Date(std::nullopt);
    const auto repeat = words ? FindRepeat(parts.shown) : std::nullopt;
    if (repeat) parts.Remove(*repeat);
    tasks.push_back({line, whole.begin, glyph.done,
                     words ? std::optional(words->due) : std::nullopt,
                     words ? words->repeat : std::nullopt,
                     std::string(Part(source, whole)), TitleOf(parts.text),
                     step});
  }
  return tasks;
}

std::optional<TextEdit> SetDue(std::string_view source, std::size_t begin,
                               std::size_t end, const std::optional<Due>& due) {
  const Range first = LineAt(source, begin);
  // A selection that ends where a line begins is not about that line.
  const Range last = end > begin && end > 0 && source[end - 1] == '\n'
                         ? LineAt(source, std::max(begin, end - 1))
                         : LineAt(source, end);
  const Range all{first.begin, std::max(first.end, last.end)};
  LiveView view = markdown::ViewLive(source);
  // Whether it has any line that has to become a task, or is all blank.
  bool plain = false;
  bool blank = true;
  bool boxes = false;
  for (std::size_t at = all.begin; at <= all.end;) {
    const Range line = LineAt(source, at);
    if (line.begin < line.end &&
        view.bytes[line.begin].look == Look::kCodeBlock) {
      return std::nullopt;
    }
    const auto text = Part(source, line);
    if (BoxIn(view, line)) {
      boxes = true;
    } else if (!std::all_of(text.begin(), text.end(), Blank)) {
      plain = true;
      blank = false;
    }
    const auto next = source.find('\n', line.end);
    if (next == std::string_view::npos) break;
    at = next + 1;
  }
  std::string changed(source);
  std::size_t stop = all.end;
  std::size_t cursor = begin;
  if (due && (plain || (blank && !boxes))) {
    if (const auto edit = markdown::ApplyFormat(markdown::Format::kTasks,
                                                source, begin, end)) {
      changed.replace(edit->begin, edit->end - edit->begin, edit->text);
      stop += changed.size() - source.size();
      cursor = edit->selection_begin;
      view = markdown::ViewLive(changed);
    }
  }
  TextEdit edit{all.begin, all.end, "", all.begin, 0};
  for (std::size_t at = all.begin; at <= stop;) {
    const Range line = LineAt(changed, at);
    const Glyph* box = BoxIn(view, line);
    const std::size_t from = box ? TextOf(*box, line) : line.end;
    edit.text += Part(changed, {line.begin, from});
    // The cursor stays in the same place of the text, or at its end.
    if (at == all.begin && begin == end) {
      edit.selection_begin = std::min(cursor, all.begin + edit.text.size());
    }
    if (box) {
      const Range text{from, line.end};
      Dated parts{std::string(Part(changed, text)),
                  TaskText(changed, view, text.begin, text.end),
                  std::max(cursor, from) - from};
      parts.Date(due);
      if (at == all.begin && begin == end && cursor >= from) {
        edit.selection_begin = all.begin + edit.text.size() + parts.cursor;
      }
      edit.text += parts.text;
    }
    const auto next = changed.find('\n', line.end);
    if (next == std::string_view::npos || next >= stop) break;
    edit.text += changed.substr(line.end, next + 1 - line.end);
    at = next + 1;
  }
  if (edit.text == Part(source, all)) return std::nullopt;
  edit.selection_end =
      begin == end ? edit.selection_begin : edit.begin + edit.text.size();
  return edit;
}

std::optional<Due> DueAt(std::string_view source, std::size_t position) {
  const LiveView view = markdown::ViewLive(source);
  const Range line = LineAt(source, position);
  const Glyph* box = BoxIn(view, line);
  if (!box) return std::nullopt;
  const auto words =
      FindDue(TaskText(source, view, TextOf(*box, line), line.end));
  return words ? std::optional(words->due) : std::nullopt;
}

std::optional<TaskTick> TickTask(std::string_view source, std::size_t position,
                                 Day today) {
  const LiveView view = markdown::ViewLive(source);
  const Range line = LineAt(source, position);
  const Glyph* box = BoxIn(view, line);
  if (!box) return std::nullopt;
  const std::size_t mark = box->begin + 1;
  const TextEdit flip{mark, mark + 1, box->done ? " " : "x", position,
                      position};
  if (box->done) return TaskTick{flip, std::nullopt};
  const Range text{TextOf(*box, line), line.end};
  Dated parts{std::string(Part(source, text)),
              TaskText(source, view, text.begin, text.end)};
  const auto words = FindDue(parts.shown);
  const auto next = words && words->repeat
                        ? NextAfter(words->due, *words->repeat, today)
                        : std::nullopt;
  if (!next) return TaskTick{flip, std::nullopt};
  parts.Date(next->due);
  parts.Repeats(next->repeat);
  auto edit =
      markdown::EditBetween(Part(source, text), parts.text,
                            std::max(position, text.begin) - text.begin);
  edit.begin += text.begin;
  edit.end += text.begin;
  edit.selection_begin += text.begin;
  edit.selection_end = edit.selection_begin;
  return TaskTick{std::move(edit), next->due};
}

std::string ComesAgain(const Due& next, const Moment& now) {
  return Tr("Done. Next: {0}", DateLabel(next, now));
}

std::optional<TypedDue> FindTypedDue(std::string_view source,
                                     const LiveView& view, std::size_t position,
                                     const Moment& now) {
  const Range line = LineAt(source, position);
  const Glyph* box = BoxIn(view, line);
  if (!box || box->done) return std::nullopt;
  const std::size_t from = TextOf(*box, line);
  auto text = TaskText(source, view, from, line.end);
  if (FindDue(text)) return std::nullopt;
  // When to remind may come after the date.
  while (!text.empty() && Blank(text.back())) text.pop_back();
  const auto word = text.find_last_of(" \t") + 1;
  const auto reminds = ReadReminds(std::string_view(text).substr(word));
  if (!reminds.empty()) text.resize(word);
  const auto typed = DateAtEnd(text, now);
  if (!typed) return std::nullopt;
  std::size_t end = line.end;
  while (Blank(source[end - 1])) --end;
  Due due = typed->phrase.When(now);
  due.reminds = reminds;
  const auto& repeat = typed->phrase.repeat;
  // It says already how it repeats.
  if (repeat && FindRepeat(text)) return std::nullopt;
  return TypedDue{from + typed->begin, end, due, repeat};
}

std::string TypedLabel(const TypedDue& typed, const Moment& now) {
  return WithRemind(WithRepeat(DateLabel(typed.due, now), typed.repeat),
                    typed.due);
}

TextEdit WriteTypedDue(const TypedDue& typed) {
  auto words = WordsFor(typed.due, typed.repeat);
  const std::size_t after = typed.begin + words.size();
  return {typed.begin, typed.end, std::move(words), after, after};
}

void DateTyping::Follow(std::size_t begin, std::size_t removed,
                        std::size_t added) {
  // What comes right after it was not typed, or Type is told.
  if (!typed_ || begin >= *typed_) return;
  *typed_ = std::max(begin, *typed_ - std::min(removed, *typed_)) + added;
}

std::optional<TypedDue> DateTyping::Pending(std::string_view source,
                                            const LiveView& view,
                                            const Moment& now) const {
  if (!typed_ || *typed_ > source.size()) return std::nullopt;
  const auto line = Part(source, LineAt(source, *typed_));
  if (std::any_of(left_alone_.begin(), left_alone_.end(),
                  [line](const std::string& one) {
                    return line.starts_with(one);
                  })) {
    return std::nullopt;
  }
  auto found = FindTypedDue(source, view, *typed_, now);
  if (found && *typed_ <= found->begin) return std::nullopt;
  return found;
}

TextEdit DateTyping::Convert(std::string_view source, const TypedDue& typed) {
  converted_ = Part(source, LineAt(source, typed.begin));
  typed_.reset();
  return WriteTypedDue(typed);
}

void DateTyping::Undo(std::string_view source) {
  typed_.reset();
  if (converted_.empty()) return;
  for (auto at = source.find(converted_); at != std::string_view::npos;
       at = source.find(converted_, at + 1)) {
    if (Part(source, LineAt(source, at)) != converted_) continue;
    left_alone_.push_back(std::move(converted_));
    converted_.clear();
    return;
  }
}

std::size_t EndOfTask(std::string_view source, const Task& task) {
  std::optional<std::size_t> same;
  std::size_t distance = 0;
  std::size_t numbered = source.size();
  std::size_t line = 1;
  for (std::size_t at = 0;; ++line) {
    const Range range = LineAt(source, at);
    if (line == task.line) numbered = range.end;
    const auto away = line > task.line ? line - task.line : task.line - line;
    if (Part(source, range) == task.source && (!same || away < distance)) {
      same = range.end;
      distance = away;
    }
    const auto next = source.find('\n', range.end);
    if (next == std::string_view::npos) break;
    at = next + 1;
  }
  return same.value_or(numbered);
}

std::optional<TextEdit> ChangeTask(std::string_view source, std::size_t line,
                                   std::string_view text,
                                   const TaskChange& change, Day today) {
  // The same line may have moved, and may be there more than once.
  const auto found = FindTask(source, line, text);
  if (!found) return std::nullopt;
  const Range range{found->begin, found->begin + found->source.size()};
  TextEdit edit{range.begin, range.end, found->source, 0, 0};
  if (change.move) {
    if (auto moved = SetDue(source, range.begin, range.begin, change.due)) {
      edit.text = std::move(moved->text);
    }
  }
  if (change.done && *change.done != found->done) {
    // One that repeats is done by moving it, wherever that is.
    if (!found->repeat || !change.move || !change.due) {
      std::string note(source);
      note.replace(range.begin, found->source.size(), edit.text);
      if (const auto tick = TickTask(note, range.begin, today)) {
        edit.text.replace(tick->edit.begin - range.begin,
                          tick->edit.end - tick->edit.begin, tick->edit.text);
      }
    }
  }
  edit.selection_begin = edit.selection_end = edit.begin + edit.text.size();
  return edit;
}

std::optional<std::string> AddTask(std::string_view source,
                                   std::string_view text, const Moment& now,
                                   bool dated) {
  std::string task(text);
  std::replace(task.begin(), task.end(), '\n', ' ');
  const auto first = task.find_first_not_of(" \t\r");
  if (first == std::string::npos) return std::nullopt;
  task.erase(0, first);
  while (Blank(task.back())) task.pop_back();
  std::string line = "- [ ] " + task;
  if (const auto typed = FindTypedDue(line, markdown::ViewLive(line), 0, now)) {
    line.replace(typed->begin, typed->end - typed->begin,
                 WordsFor(typed->due, typed->repeat));
  } else if (dated && !DueAt(line, 0)) {
    line += " " + WordsFor({now.day});
  }
  return Append(source, line);
}

std::optional<TaskTaken> TakeTask(std::string_view from, std::size_t line,
                                  std::string_view text) {
  const auto task = FindTask(from, line, text);
  if (!task) return std::nullopt;
  const auto indent = Indent(task->source);
  // Its own indentation is of no use there, nor below it.
  const auto shift = task->source.find_first_not_of(" \t");
  std::string lines = task->source.substr(shift);
  std::size_t end = task->begin + task->source.size();
  std::string gap;
  for (std::size_t at = end;;) {
    const auto next = from.find('\n', at);
    if (next == std::string_view::npos) break;
    const Range below = LineAt(from, next + 1);
    const auto shown = Part(from, below);
    at = below.end;
    if (IsBlank(shown)) {
      gap += '\n';
      continue;
    }
    if (Indent(shown) <= indent) break;
    lines += gap + '\n' + std::string(shown.substr(shift));
    gap.clear();
    end = below.end;
  }
  if (end < from.size() && from[end] == '\r') ++end;
  if (end < from.size() && from[end] == '\n') ++end;
  std::string left(from.substr(0, task->begin));
  left += from.substr(end);
  return TaskTaken{std::move(left), std::move(lines)};
}

std::optional<TaskMove> MoveTask(std::string_view from, std::size_t line,
                                 std::string_view text, std::string_view to) {
  auto taken = TakeTask(from, line, text);
  if (!taken) return std::nullopt;
  return TaskMove{std::move(taken->left), Append(to, taken->lines)};
}

Agenda MakeAgenda(std::vector<DueTask> tasks, Day today, int ahead) {
  std::erase_if(tasks, [](const DueTask& one) {
    return !one.task.due;
  });
  std::sort(tasks.begin(), tasks.end(),
            [](const DueTask& one, const DueTask& other) {
              const auto key = [](const DueTask& due) {
                const Due& when = *due.task.due;
                return std::tuple(when.day,
                                  when.time.value_or(std::chrono::hours(24)),
                                  std::string_view(due.id), due.task.line);
              };
              return key(one) < key(other);
            });
  Agenda agenda;
  for (auto& one : tasks) {
    const int days = DaysBetween(today, one.task.due->day);
    if (days > ahead) break;
    (days < 0    ? agenda.overdue
     : days == 0 ? agenda.today
                 : agenda.soon)
        .push_back(std::move(one));
  }
  return agenda;
}

}  // namespace mandua
