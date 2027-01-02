#include "mandua/date_picker.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <utility>

#include "mandua/fuzzy.h"
#include "mandua/language.h"

namespace mandua {
namespace {

std::string_view Trim(std::string_view text) {
  const auto first = text.find_first_not_of(' ');
  if (first == std::string_view::npos) return {};
  return text.substr(first, text.find_last_not_of(' ') - first + 1);
}

// What reminds, with the usual way said and never as none.
Reminds Effective(const Reminds& reminds, bool timed) {
  if (reminds.empty()) {
    return timed ? Reminds{{Remind::Kind::kBefore, std::chrono::minutes(0)}}
                 : Reminds{};
  }
  return reminds.front().kind == Remind::Kind::kNever ? Reminds{} : reminds;
}

constexpr int kMostCount = 999;

// How many were typed, or 0 if that is not possible.
int CountOf(std::string_view text) {
  text = Trim(text);
  int count = 0;
  const char* end = text.data() + text.size();
  const auto read = std::from_chars(text.data(), end, count);
  const bool good = read.ec == std::errc() && read.ptr == end && count > 0 &&
                    count <= kMostCount;
  return good ? count : 0;
}

std::chrono::minutes LengthOf(RemindUnit unit) {
  switch (unit) {
    case RemindUnit::kMinutes:
      return std::chrono::minutes(1);
    case RemindUnit::kHours:
      return std::chrono::hours(1);
    case RemindUnit::kDays:
      return std::chrono::days(1);
    case RemindUnit::kWeeks:
      break;
  }
  return std::chrono::weeks(1);
}

}  // namespace

std::string UnitName(RemindUnit unit) {
  switch (unit) {
    case RemindUnit::kMinutes:
      return Tr("minutes");
    case RemindUnit::kHours:
      return Tr("hours");
    case RemindUnit::kDays:
      return Tr("days");
    case RemindUnit::kWeeks:
      break;
  }
  return Tr("weeks");
}

std::vector<DateChoice> DateChoices(std::string_view query, const Moment& now,
                                    const std::optional<Due>& before) {
  const int weekday = WeekdayOf(now.day);
  const Day weekend = AddDays(now.day, std::max(0, 5 - weekday));
  const auto row = [](std::string label, Day day) {
    return DateChoice{std::move(label), ShortDay(day), Due{day}};
  };
  const DateChoice fixed[] = {
      row(Tr("Today"), now.day),
      row(Tr("Tomorrow"), AddDays(now.day, 1)),
      row(Tr("This weekend"), weekend),
      row(Tr("Next week"), AddDays(now.day, 7 - weekday)),
      {Tr("No date"), Tr("Del"), std::nullopt},
  };
  std::vector<DateChoice> choices;
  if (const auto phrase = ReadPhrase(query, now)) {
    const Due due = phrase->When(now, before);
    choices.push_back({FullDate(due), "", due});
  }
  const FuzzyQuery words(query);
  for (const auto& choice : fixed) {
    // What was typed says the same already, and maybe a time.
    if (!choices.empty() && choice.due && choices.front().due &&
        choices.front().due->day == choice.due->day && !words.Empty()) {
      continue;
    }
    if (words.Empty() || words.Match(choice.label)) choices.push_back(choice);
  }
  return choices;
}

std::optional<DayTime> ReadTimeField(std::string_view text, const Moment& now) {
  text = Trim(text);
  if (const auto time = ReadTime(text)) return time;
  int hour = 0;
  const char* end = text.data() + text.size();
  if (const auto read = std::from_chars(text.data(), end, hour);
      read.ec == std::errc() && read.ptr == end) {
    if (hour < 0 || hour > 23) return std::nullopt;
    return std::chrono::hours(hour);
  }
  const auto phrase = ReadPhrase(text, now);
  if (!phrase || phrase->day) return std::nullopt;
  return phrase->time;
}

std::array<Day, kCalendarDays> CalendarPage(Day month) {
  const Day first = month.year() / month.month() / std::chrono::day(1);
  const int before = WeekdayOf(first);
  std::array<Day, kCalendarDays> days;
  for (std::size_t i = 0; i < days.size(); ++i) {
    days[i] = AddDays(first, static_cast<int>(i) - before);
  }
  return days;
}

DatePicker::DatePicker(const Moment& now, const std::optional<Due>& before)
    : now_(now), before_(before), day_(now.day), month_(now.day) {
  if (before && before->time) time_ = WriteTime(*before->time);
  if (before) {
    (before->time ? reminds_timed_ : reminds_day_) = before->reminds;
  }
  SetQuery("");
}

void DatePicker::SetQuery(std::string_view query) {
  choices_ = DateChoices(query, now_, before_);
  Select(0);
  // Accepting it as it opens changes nothing.
  if (query.empty() && before_ && before_->day != now_.day) Pick(before_->day);
  settled_ = !query.empty();
  time_last_ = false;
}

void DatePicker::SetTime(std::string_view text) {
  if (text == time_) return;
  time_ = text;
  time_last_ = true;
  if (settled_) return;
  if (before_) {
    Pick(before_->day);
  } else if (const auto time = ReadTimeField(time_, now_);
             time && *time < now_.time) {
    Pick(AddDays(now_.day, 1));
  } else {
    Select(0);
  }
  // The day still follows the time while that is being typed.
  settled_ = false;
}

void DatePicker::ToggleTime(DayTime time) {
  SetTime(ChosenTime() == time ? "" : WriteTime(time));
  // Also if the field was empty, and the time from the list.
  time_last_ = true;
}

void DatePicker::StepTime(int delta) {
  const auto now = ChosenTime();
  std::optional<DayTime> next;
  for (const DayTime time : kUsualTimes) {
    if (delta > 0 && !next && (!now || time > *now)) next = time;
    if (delta < 0 && (!now || time < *now)) next = time;
  }
  SetTime(next ? WriteTime(*next) : "");
  time_last_ = true;
}

std::optional<DayTime> DatePicker::ChosenTime() const {
  const auto answer = Answer();
  return answer && answer->due ? answer->due->time : std::nullopt;
}

std::vector<RemindChoice> DatePicker::Reminders() const {
  using Kind = Remind::Kind;
  const auto answer = Answer();
  if (!answer || !answer->due) return {};
  const bool timed = answer->due->time.has_value();
  Reminds offered;
  if (timed) {
    for (const int minutes : {0, 10, 30, 60, 24 * 60}) {
      offered.push_back({Kind::kBefore, std::chrono::minutes(minutes)});
    }
  } else {
    offered = {{Kind::kAt, kMorning}, {Kind::kAt, kUsualTimes[2]}};
  }
  // Those that the task had may be others.
  if (before_ && before_->time.has_value() == timed) {
    for (const Remind& one : before_->reminds) {
      if (one.kind != Kind::kNever) offered.push_back(one);
    }
  }
  for (const Remind& one : RemindsFor(*answer->due, added_)) {
    offered.push_back(one);
  }
  const auto chosen = Effective(answer->due->reminds, timed);
  std::vector<RemindChoice> choices;
  for (const Remind& one : Ordered(std::move(offered))) {
    choices.push_back(
        {ShortRemind(one), one,
         std::find(chosen.begin(), chosen.end(), one) != chosen.end()});
  }
  choices.push_back({ShortRemind({}), {}, chosen.empty()});
  return choices;
}

void DatePicker::ToggleRemind(std::size_t index) {
  const auto choices = Reminders();
  if (index > choices.size() || choices.empty()) return;
  remind_at_ = index;
  if (index == choices.size()) return StartAdding();
  Reminds chosen;
  for (std::size_t i = 0; i + 1 < choices.size(); ++i) {
    if (index + 1 == choices.size()) break;
    if (choices[i].chosen != (i == index)) chosen.push_back(choices[i].remind);
  }
  SetReminds(std::move(chosen));
}

void DatePicker::SetReminds(Reminds chosen) {
  const bool timed = ChosenTime().has_value();
  // The usual way needs no words.
  if (chosen == Effective({}, timed)) {
    chosen.clear();
  } else if (chosen.empty()) {
    chosen.push_back({});
  }
  (timed ? reminds_timed_ : reminds_day_) = std::move(chosen);
  if (settled_ || !before_) return;
  // Only this changes, so the task keeps its day.
  Pick(before_->day);
  settled_ = false;
}

std::size_t DatePicker::RemindAt() const {
  const auto count = Reminders().size();
  return count == 0 ? 0 : std::min(remind_at_, count);
}

void DatePicker::StepRemind(int delta) {
  const std::size_t at = RemindAt();
  if (delta < 0 && at == 0) return;
  remind_at_ = delta < 0 ? at - 1 : at + 1;
  remind_at_ = RemindAt();
}

void DatePicker::StartAdding() {
  remind_at_ = Reminders().size();
  adding_ = ChosenTime() ? NewRemind{"15", RemindUnit::kMinutes}
                         : NewRemind{"1", RemindUnit::kDays};
}

std::optional<NewRemind> DatePicker::Adding() const {
  const auto answer = Answer();
  return answer && answer->due ? adding_ : std::nullopt;
}

void DatePicker::SetCount(std::string_view text) {
  if (adding_) adding_->count = text;
}

void DatePicker::StepCount(int delta) {
  if (!adding_) return;
  const int count = CountOf(adding_->count) + delta;
  adding_->count = std::to_string(std::clamp(count, 1, kMostCount));
}

std::vector<RemindUnit> DatePicker::Units() const {
  if (!ChosenTime()) return {RemindUnit::kDays, RemindUnit::kWeeks};
  return {RemindUnit::kMinutes, RemindUnit::kHours, RemindUnit::kDays,
          RemindUnit::kWeeks};
}

RemindUnit DatePicker::Unit() const {
  const auto unit = adding_ ? adding_->unit : RemindUnit::kMinutes;
  return std::max(unit, Units().front());
}

void DatePicker::SetUnit(RemindUnit unit) {
  if (adding_) adding_->unit = unit;
}

void DatePicker::StepUnit(int delta) {
  const auto units = Units();
  const int next = static_cast<int>(Unit()) + delta;
  SetUnit(static_cast<RemindUnit>(std::clamp(
      next, static_cast<int>(units.front()), static_cast<int>(units.back()))));
}

std::string DatePicker::AddingHint() const {
  return ChosenTime() ? Tr("before")
                      : Tr("before, at {0}", WriteTime(kMorning));
}

bool DatePicker::Add() {
  const auto adding = Adding();
  const int count = adding ? CountOf(adding->count) : 0;
  if (count == 0) return false;
  const Remind added{Remind::Kind::kBefore, count * LengthOf(Unit())};
  const bool timed = ChosenTime().has_value();
  Reminds chosen = Effective(Answer()->due->reminds, timed);
  chosen.push_back(added);
  added_.push_back(added);
  adding_.reset();
  SetReminds(Ordered(std::move(chosen)));
  const auto choices = Reminders();
  const auto at = std::find_if(choices.begin(), choices.end(),
                               [&added](const RemindChoice& one) {
                                 return one.remind == added;
                               });
  remind_at_ = static_cast<std::size_t>(at - choices.begin());
  return true;
}

std::string DatePicker::Summary() const {
  if (!TimeIsValid()) return Tr("No such time");
  const auto answer = Answer();
  if (!answer) return Tr("No such date");
  return answer->due ? WithRemind(FullDate(*answer->due), *answer->due)
                     : Tr("No date");
}

bool DatePicker::TimeIsValid() const {
  return Trim(time_).empty() || ReadTimeField(time_, now_).has_value();
}

void DatePicker::Select(std::size_t index) {
  selected_ = index;
  picked_ = false;
  settled_ = true;
  if (const auto day = Chosen()) day_ = month_ = *day;
}

void DatePicker::Step(int delta) {
  if (choices_.empty()) return;
  // From the day of the task, which is in no row, to the first or the last one.
  if (picked_ && !settled_) return Select(delta > 0 ? 0 : choices_.size() - 1);
  const int count = static_cast<int>(choices_.size());
  const int next = (static_cast<int>(selected_) + delta) % count;
  Select(static_cast<std::size_t>((next + count) % count));
}

void DatePicker::GoTo(Part part) {
  part_ = part;
  // It shows a day even if the list says none.
  if (part == Part::kCalendar && !Chosen()) Pick(day_);
}

std::optional<Day> DatePicker::Chosen() const {
  if (picked_) return day_;
  if (selected_ >= choices_.size() || !choices_[selected_].due) {
    return std::nullopt;
  }
  return choices_[selected_].due->day;
}

void DatePicker::Pick(Day day) {
  picked_ = true;
  settled_ = true;
  day_ = month_ = day;
}

void DatePicker::MoveDay(int days) {
  Pick(AddDays(Chosen().value_or(day_), days));
}

void DatePicker::MoveMonth(int months) {
  if (part_ == Part::kCalendar) {
    Pick(AddMonths(Chosen().value_or(day_), months));
  } else {
    month_ = AddMonths(month_, months);
  }
}

std::optional<DateAnswer> DatePicker::Answer() const {
  if (!TimeIsValid()) return std::nullopt;
  const auto time = ReadTimeField(time_, now_);
  std::optional<Due> due;
  if (picked_) {
    due = Due{day_, time};
  } else {
    if (selected_ >= choices_.size()) return std::nullopt;
    due = choices_[selected_].due;
    if (due && (time_last_ || !due->time)) due->time = time;
  }
  if (due) due->reminds = due->time ? reminds_timed_ : reminds_day_;
  return DateAnswer{due};
}

}  // namespace mandua
