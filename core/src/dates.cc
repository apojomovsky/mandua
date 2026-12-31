#include "mandua/dates.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <ctime>
#include <initializer_list>
#include <span>
#include <utility>
#include <vector>

#include "mandua/text.h"

namespace mandua {
namespace {

using std::chrono::days;
using std::chrono::sys_days;

constexpr DayTime kNoon = std::chrono::hours(12);
// The longest date has fewer words than this.
constexpr std::size_t kMostWords = 13;
// Dates further than this show their year.
constexpr int kFar = 180;

struct Names {
  // Names of days begin on Monday. These are to be shown, and the others are
  // what is read, without accents.
  std::array<std::string_view, 7> shown_days;
  std::array<std::string_view, 7> days;
  std::array<std::string_view, 7> short_days;
  std::array<std::string_view, 7> letters;
  std::array<std::string_view, 12> months;
  std::array<std::string_view, 12> short_months;
};

constexpr Names kEnglish = {
    {"monday", "tuesday", "wednesday", "thursday", "friday", "saturday",
     "sunday"},
    {"monday", "tuesday", "wednesday", "thursday", "friday", "saturday",
     "sunday"},
    {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"},
    {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"},
    {"January", "February", "March", "April", "May", "June", "July", "August",
     "September", "October", "November", "December"},
    {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct",
     "Nov", "Dec"}};

constexpr Names kSpanish = {
    {"lunes", "martes", "miércoles", "jueves", "viernes", "sábado", "domingo"},
    {"lunes", "martes", "miercoles", "jueves", "viernes", "sabado", "domingo"},
    {"lun", "mar", "mié", "jue", "vie", "sáb", "dom"},
    {"lu", "ma", "mi", "ju", "vi", "sá", "do"},
    {"enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto",
     "septiembre", "octubre", "noviembre", "diciembre"},
    {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct",
     "nov", "dic"}};

// From one to ten.
constexpr std::string_view kEnglishNumbers[] = {"one",  "two", "three", "four",
                                                "five", "six", "seven", "eight",
                                                "nine", "ten"};
constexpr std::string_view kSpanishNumbers[] = {
    "un",   "dos",   "tres", "cuatro", "cinco",
    "seis", "siete", "ocho", "nueve",  "diez"};

// Words before a date that say that it is not when the task is due.
constexpr std::string_view kDenials[] = {
    "every",  "each",    "last",  "since", "until",   "till",    "from",
    "before", "after",   "the",   "a",     "for",     "of",      "to",
    "cada",   "todos",   "los",   "las",   "la",      "una",     "esta",
    "hasta",  "desde",   "antes", "del",   "de",      "pasado",  "tras",
    "entre",  "between", "and",   "y",     "or",      "o",       "than",
    "not",    "almost",  "casi",  "todas", "weekday", "morning", "first",
    "primer"};

const Names& SpokenNames() {
  return Spoken() == Language::kSpanish ? kSpanish : kEnglish;
}

// Letters without case nor accents; others are as good as unknown.
std::string Plain(std::string_view text) {
  std::string plain;
  for (const char32_t letter : FoldLetters(text).letters) {
    plain += letter < 0x80 ? static_cast<char>(letter) : '?';
  }
  return plain;
}

bool Blank(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool Digit(char c) {
  return c >= '0' && c <= '9';
}

std::optional<int> ReadNumber(std::string_view text, std::size_t most) {
  int number = 0;
  if (text.empty() || text.size() > most ||
      !std::all_of(text.begin(), text.end(), Digit)) {
    return std::nullopt;
  }
  std::from_chars(text.data(), text.data() + text.size(), number);
  return number;
}

struct Word {
  std::string text;
  std::size_t begin;
};

std::vector<Word> WordsOf(std::string_view text) {
  std::vector<Word> words;
  for (std::size_t at = 0; at < text.size();) {
    if (Blank(text[at])) {
      ++at;
      continue;
    }
    std::size_t end = at;
    while (end < text.size() && !Blank(text[end])) ++end;
    auto plain = Plain(text.substr(at, end - at));
    while (plain.size() > 1 && (plain.back() == ',' || plain.back() == '.')) {
      plain.pop_back();
    }
    words.push_back({std::move(plain), at});
    at = end;
  }
  return words;
}

Day LastOf(std::chrono::year_month month) {
  return Day(month / std::chrono::last);
}

// What was read, and whether it could as well be something else.
struct Reading {
  Phrase phrase;
  bool doubtful = false;
};

// Reads all of some words as a date in one language.
class Reader {
 public:
  Reader(std::span<const Word> words, const Moment& now, bool spanish)
      : words_(words),
        now_(now),
        spanish_(spanish),
        names_(spanish ? kSpanish : kEnglish) {}

  std::optional<Reading> Read() {
    Reading reading;
    bool sure_time = false;
    while (at_ < words_.size()) {
      const std::size_t before = at_;
      if (!reading.phrase.time) {
        if (auto time = ReadClock(sure_time)) {
          reading.phrase.time = time;
          continue;
        }
        at_ = before;
      }
      if (!reading.phrase.repeat) {
        if (ReadRepeat(reading.phrase)) continue;
        at_ = before;
      }
      if (reading.phrase.day || weekday_ || month_day_ ||
          !ReadDate(reading.phrase)) {
        return std::nullopt;
      }
    }
    Phrase& phrase = reading.phrase;
    if (!phrase.day && !phrase.time && !phrase.repeat) return std::nullopt;
    if (weekday_ || month_day_) {
      if (phrase.day) return std::nullopt;
      phrase.day = Begin(phrase.time);
    }
    reading.doubtful = !phrase.repeat && ((!phrase.day && !sure_time) ||
                                          (short_ && !phrase.time));
    return reading;
  }

 private:
  // The first of the days that were named for a task that repeats, which may be
  // today if its hour is still to come.
  std::optional<Day> Begin(const std::optional<DayTime>& time) const {
    const int past = time && *time <= now_.time ? 1 : 0;
    const Day from = AddDays(now_.day, past);
    if (weekday_) {
      return AddDays(from, (*weekday_ - WeekdayOf(from) + 7) % 7);
    }
    for (int i = 0; i < 3; ++i) {
      const Day day =
          (from.year() / from.month() + std::chrono::months(i)) / *month_day_;
      if (day.ok() && day >= from) return day;
    }
    return std::nullopt;
  }

  bool Repeats(Phrase& phrase, Repeat::Unit unit, int count = 1) const {
    phrase.repeat = Repeat{unit, count};
    return true;
  }

  std::optional<Repeat::Unit> ReadUnit() {
    using Unit = Repeat::Unit;
    struct Name {
      std::string_view one;
      std::string_view many;
      Unit unit;
    };
    static constexpr Name english[] = {{"day", "days", Unit::kDay},
                                       {"week", "weeks", Unit::kWeek},
                                       {"month", "months", Unit::kMonth},
                                       {"year", "years", Unit::kYear}};
    static constexpr Name spanish[] = {{"dia", "dias", Unit::kDay},
                                       {"semana", "semanas", Unit::kWeek},
                                       {"mes", "meses", Unit::kMonth},
                                       {"ano", "anos", Unit::kYear}};
    for (const Name& name : spanish_ ? spanish : english) {
      if (Eat({name.one}) || Eat({name.many})) return name.unit;
    }
    return std::nullopt;
  }

  // Such as "every 2 weeks", "every friday" and "the 14th of every month".
  bool ReadRepeat(Phrase& phrase) {
    using Unit = Repeat::Unit;
    const std::size_t before = at_;
    // The day of the month may go first.
    if (spanish_) {
      Eat({"el"});
      Eat({"dia"});
    } else {
      Eat({"on"});
      Eat({"the"});
    }
    if (const auto day = ReadDayNumber()) {
      if (spanish_
              ? Eat({"de", "cada", "mes"}) ||
                    Eat({"de", "todos", "los", "meses"})
              : Eat({"of", "every", "month"}) || Eat({"of", "each", "month"})) {
        month_day_ = day;
        return Repeats(phrase, Unit::kMonth);
      }
    }
    at_ = before;
    struct Adverb {
      std::string_view english;
      std::string_view spanish;
      Unit unit;
    };
    static constexpr Adverb adverbs[] = {
        {"daily", "diariamente", Unit::kDay},
        {"weekly", "semanalmente", Unit::kWeek},
        {"monthly", "mensualmente", Unit::kMonth},
        {"yearly", "anualmente", Unit::kYear}};
    for (const Adverb& adverb : adverbs) {
      if (Eat({spanish_ ? adverb.spanish : adverb.english})) {
        return Repeats(phrase, adverb.unit);
      }
    }
    if (spanish_) {
      // As they say every other day there, with "de" or without.
      const auto alternate = [this] {
        return Eat({"por", "medio"}) || Eat({"de", "por", "medio"});
      };
      if (Eat({"dia"}) && alternate()) return Repeats(phrase, Unit::kDay, 2);
      at_ = before;
      if (Eat({"semana"}) && alternate()) {
        return Repeats(phrase, Unit::kWeek, 2);
      }
      at_ = before;
      Eat({"el"});
      if (const auto day = ReadDayName(); day && alternate()) {
        weekday_ = day;
        return Repeats(phrase, Unit::kWeek, 2);
      }
      at_ = before;
    }
    if (spanish_
            ? !Eat({"cada"}) && !Eat({"todos", "los"}) && !Eat({"todas", "las"})
            : !Eat({"every"}) && !Eat({"each"})) {
      return false;
    }
    const std::size_t after = at_;
    int count = 1;
    if (!spanish_ && Eat({"other"})) count = 2;
    if (const auto day = ReadDayName()) {
      weekday_ = day;
      return Repeats(phrase, Unit::kWeek, count);
    }
    if (count == 1) count = ReadCount().value_or(1);
    if (const auto unit = ReadUnit(); unit && count > 0) {
      if (*unit == Unit::kMonth) ReadDayOfMonth();
      return Repeats(phrase, *unit, count);
    }
    // A birthday.
    at_ = after;
    return !phrase.day && ReadMonth(phrase) && Repeats(phrase, Unit::kYear);
  }

  // Such as "on the 14th", after a month; not the day of "on the 14 of may".
  void ReadDayOfMonth() {
    const std::size_t before = at_;
    if (spanish_) {
      if (Eat({"el"})) Eat({"dia"});
    } else if (Eat({"on"})) {
      Eat({"the"});
    }
    const auto day = at_ > before ? ReadDayNumber() : std::nullopt;
    const std::size_t after = at_;
    if (day) Eat({spanish_ ? "de" : "of"});
    if (!day || ReadMonthName()) {
      at_ = before;
      return;
    }
    at_ = after;
    month_day_ = day;
  }

  // The name of a day of the week, also of many of them.
  std::optional<int> ReadDayName() {
    std::string_view word = Next();
    for (int i = 0; i < 7; ++i) {
      if (names_.days[i] != word && Plain(names_.short_days[i]) != word &&
          (!spanish_ || word != std::string(names_.days[i]) + "s")) {
        continue;
      }
      ++at_;
      return i;
    }
    return std::nullopt;
  }

  // Goes past some words if they come next.
  bool Eat(std::initializer_list<std::string_view> wanted) {
    if (wanted.size() > words_.size() - at_) return false;
    std::size_t next = at_;
    for (const auto word : wanted) {
      if (words_[next++].text != word) return false;
    }
    at_ = next;
    return true;
  }

  std::string_view Next() const {
    return at_ < words_.size() ? std::string_view(words_[at_].text)
                               : std::string_view();
  }

  std::optional<DayTime> ReadClock(bool& sure) {
    const bool at =
        spanish_ ? Eat({"a", "las"}) || Eat({"a", "la"}) : Eat({"at"});
    if (spanish_ ? Eat({"al", "mediodia"}) || Eat({"mediodia"})
                 : Eat({"noon"})) {
      sure = true;
      return kNoon;
    }
    std::string_view word = Next();
    std::size_t digits = 0;
    while (digits < word.size() && Digit(word[digits])) ++digits;
    const auto hour = ReadNumber(word.substr(0, digits), 2);
    if (!hour) return std::nullopt;
    word.remove_prefix(digits);
    int minute = 0;
    bool minutes = false;
    if (word.starts_with(':')) {
      const auto read = ReadNumber(word.substr(1, 2), 2);
      if (!read || word.size() < 3 || *read > 59) return std::nullopt;
      minute = *read;
      minutes = true;
      word.remove_prefix(3);
    }
    ++at_;
    int half = -1;
    if (word.empty()) {
      half = ReadHalf();
    } else if (word == "am" || word == "a.m") {
      half = 0;
    } else if (word == "pm" || word == "p.m") {
      half = 1;
    } else if ((word != "h" && word != "hs") || !spanish_) {
      return std::nullopt;
    } else {
      // "Sleep 8h" is how long, for who writes in English.
      sure = Spoken() == Language::kSpanish || at;
      minutes = true;
    }
    if (half >= 0) {
      if (*hour < 1 || *hour > 12) return std::nullopt;
      sure = true;
      return DayTime((*hour % 12 + 12 * half) * 60 + minute);
    }
    if (*hour > 23 || (!minutes && !at)) return std::nullopt;
    // "Room 21:00" may not be about time, and "at 9" may be a place.
    sure = sure || (at && minutes);
    return DayTime(*hour * 60 + minute);
  }

  // Reads which half of the day it is, or gives -1.
  int ReadHalf() {
    if (Eat({"am"}) || Eat({"a.m"})) return 0;
    if (Eat({"pm"}) || Eat({"p.m"})) return 1;
    if (!spanish_) return -1;
    if (Eat({"de", "la", "manana"})) return 0;
    if (Eat({"de", "la", "tarde"}) || Eat({"de", "la", "noche"})) return 1;
    return -1;
  }

  bool ReadDate(Phrase& phrase) {
    if (const auto day = ReadDay(Next())) {
      ++at_;
      phrase.day = day;
      return true;
    }
    if (spanish_) {
      if (!Eat({"para", "el"}) && !Eat({"para"})) Eat({"el"});
    } else if (!Eat({"on"})) {
      Eat({"by"});
    }
    return ReadNear(phrase) || ReadAfter(phrase) || ReadWeekday(phrase) ||
           ReadMonth(phrase);
  }

  bool Give(Phrase& phrase, Day day) const {
    phrase.day = day;
    return true;
  }

  bool ReadNear(Phrase& phrase) {
    const Day today = now_.day;
    const int weekday = WeekdayOf(today);
    if (spanish_) {
      if (Eat({"hoy"})) return Give(phrase, today);
      if (Eat({"pasado", "manana"})) return Give(phrase, AddDays(today, 2));
      if (Eat({"manana"})) return Give(phrase, AddDays(today, 1));
      if (Eat({"este", "fin", "de", "semana"}) ||
          Eat({"fin", "de", "semana"})) {
        return Give(phrase, AddDays(today, std::max(5 - weekday, 0)));
      }
      if (Eat({"la", "semana", "que", "viene"}) ||
          Eat({"semana", "que", "viene"}) || Eat({"la", "proxima", "semana"}) ||
          Eat({"proxima", "semana"})) {
        return Give(phrase, AddDays(today, 7 - weekday));
      }
      if (Eat({"mes", "que", "viene"}) || Eat({"proximo", "mes"})) {
        return Give(phrase, AddMonths(today, 1));
      }
      return false;
    }
    if (Eat({"today"})) return Give(phrase, today);
    if (Eat({"tomorrow"})) return Give(phrase, AddDays(today, 1));
    if (Eat({"the", "day", "after", "tomorrow"}) ||
        Eat({"day", "after", "tomorrow"})) {
      return Give(phrase, AddDays(today, 2));
    }
    if (Eat({"this", "weekend"})) {
      return Give(phrase, AddDays(today, std::max(5 - weekday, 0)));
    }
    if (Eat({"next", "week"})) return Give(phrase, AddDays(today, 7 - weekday));
    if (Eat({"next", "month"})) return Give(phrase, AddMonths(today, 1));
    return false;
  }

  std::optional<int> ReadCount() {
    const auto word = Next();
    if (word.empty()) return std::nullopt;
    if (const auto number = ReadNumber(word, 3)) {
      ++at_;
      return number;
    }
    if (word == (spanish_ ? "una" : "a") || (!spanish_ && word == "an")) {
      ++at_;
      return 1;
    }
    const auto& numbers = spanish_ ? kSpanishNumbers : kEnglishNumbers;
    const auto* found = std::find(std::begin(numbers), std::end(numbers), word);
    if (found == std::end(numbers)) return std::nullopt;
    ++at_;
    return static_cast<int>(found - std::begin(numbers)) + 1;
  }

  // Such as "in 3 days".
  bool ReadAfter(Phrase& phrase) {
    const std::size_t before = at_;
    if (!Eat({spanish_ ? "en" : "in"})) return false;
    const auto count = ReadCount();
    const auto unit = [this](std::string_view one, std::string_view many) {
      return Eat({one}) || Eat({many});
    };
    if (count) {
      if (spanish_ ? unit("dia", "dias") : unit("day", "days")) {
        return Give(phrase, AddDays(now_.day, *count));
      }
      if (spanish_ ? unit("semana", "semanas") : unit("week", "weeks")) {
        return Give(phrase, AddDays(now_.day, 7 * *count));
      }
      if (spanish_ ? unit("mes", "meses") : unit("month", "months")) {
        return Give(phrase, AddMonths(now_.day, *count));
      }
      if (spanish_ ? unit("ano", "anos") : unit("year", "years")) {
        return Give(phrase, AddMonths(now_.day, 12 * *count));
      }
      const bool hours =
          spanish_ ? unit("hora", "horas") : unit("hour", "hours");
      if ((hours || (spanish_ ? unit("minuto", "minutos")
                              : unit("minute", "minutes"))) &&
          !phrase.time) {
        const auto after = now_.time + DayTime(*count * (hours ? 60 : 1));
        phrase.time = after % days(1);
        return Give(phrase,
                    AddDays(now_.day, static_cast<int>(after / days(1))));
      }
    }
    at_ = before;
    return false;
  }

  bool ReadWeekday(Phrase& phrase) {
    const std::size_t before = at_;
    bool next = Eat({spanish_ ? "proximo" : "next"});
    if (!next) Eat({spanish_ ? "este" : "this"});
    const auto word = Next();
    for (int i = 0; i < 7; ++i) {
      const bool brief = Plain(names_.short_days[i]) == word;
      if (!brief && names_.days[i] != word) continue;
      ++at_;
      // They are also a star, a verb and the sea, and more in the other
      // language.
      const bool guest = spanish_ && Spoken() != Language::kSpanish;
      short_ = brief && (guest || (spanish_ ? i == 1 : i >= 5));
      if (spanish_ && Eat({"que", "viene"})) next = true;
      const int today = WeekdayOf(now_.day);
      // The next one is in the week after this one.
      const int ahead = next ? 7 - today + i : (i - today + 6) % 7 + 1;
      return Give(phrase, AddDays(now_.day, ahead));
    }
    at_ = before;
    return false;
  }

  std::optional<unsigned> ReadMonthName() {
    const auto word = Next();
    for (unsigned i = 0; i < 12; ++i) {
      if (Plain(names_.months[i]) != word &&
          Plain(names_.short_months[i]) != word) {
        continue;
      }
      ++at_;
      return i + 1;
    }
    return std::nullopt;
  }

  std::optional<int> ReadDayNumber() {
    std::string_view word = Next();
    if (!spanish_) {
      for (const std::string_view end : {"st", "nd", "rd", "th"}) {
        if (word.ends_with(end)) word.remove_suffix(2);
      }
    }
    const auto number = ReadNumber(word, 2);
    if (!number || *number < 1 || *number > 31) return std::nullopt;
    ++at_;
    return number;
  }

  // Such as "14 jan 2027" and "january 14".
  bool ReadMonth(Phrase& phrase) {
    const std::size_t before = at_;
    std::optional<int> day = ReadDayNumber();
    if (day) Eat({spanish_ ? "de" : "of"});
    const auto month = ReadMonthName();
    if (month && !day && !spanish_) day = ReadDayNumber();
    if (!day || !month) {
      at_ = before;
      return false;
    }
    const std::size_t after = at_;
    if (spanish_) Eat({"de"});
    if (const auto year = ReadNumber(Next(), 4); year && *year >= 1000) {
      ++at_;
      const Day named =
          std::chrono::year(*year) / static_cast<int>(*month) / *day;
      if (named.ok()) return Give(phrase, named);
      at_ = before;
      return false;
    }
    at_ = after;
    // The next one that there is, as for the 29th of February.
    for (int i = 0; i <= 8; ++i) {
      const Day named = (now_.day.year() + std::chrono::years(i)) /
                        static_cast<int>(*month) / *day;
      if (named.ok() && named >= now_.day) return Give(phrase, named);
    }
    at_ = before;
    return false;
  }

  std::span<const Word> words_;
  const Moment& now_;
  bool spanish_;
  const Names& names_;
  std::size_t at_ = 0;
  // Whether the day was a short name that is also a word.
  bool short_ = false;
  // The days on which it repeats, if they were named.
  std::optional<int> weekday_;
  std::optional<int> month_day_;
};

std::optional<Reading> ReadWords(std::span<const Word> words,
                                 const Moment& now) {
  // Both are understood, whatever the app speaks.
  const auto reading = Reader(words, now, /*spanish=*/false).Read();
  return reading ? reading : Reader(words, now, /*spanish=*/true).Read();
}

// Such as "14/1", "14/1/2027" and "14", which only count where a date goes.
std::optional<Day> ReadFigures(std::string_view text, const Moment& now) {
  std::vector<int> parts;
  while (true) {
    const auto end = std::min(text.find('/'), text.size());
    const auto part = ReadNumber(text.substr(0, end), parts.size() < 2 ? 2 : 4);
    if (!part || parts.size() == 3) return std::nullopt;
    parts.push_back(*part);
    if (end == text.size()) break;
    text.remove_prefix(end + 1);
  }
  if (parts.size() == 1) {
    for (int i = 0; i < 3; ++i) {
      const auto month =
          now.day.year() / now.day.month() + std::chrono::months(i);
      const Day day = month / parts[0];
      if (day.ok() && day >= now.day) return day;
    }
    return std::nullopt;
  }
  // The day goes first unless that is no date.
  if (parts[1] > 12) std::swap(parts[0], parts[1]);
  if (parts.size() == 3) {
    const int year = parts[2] < 100 ? 2000 + parts[2] : parts[2];
    const Day day = std::chrono::year(year) / parts[1] / parts[0];
    return day.ok() ? std::optional(day) : std::nullopt;
  }
  for (int i = 0; i <= 8; ++i) {
    const Day day =
        (now.day.year() + std::chrono::years(i)) / parts[1] / parts[0];
    if (day.ok() && day >= now.day) return day;
  }
  return std::nullopt;
}

bool Denies(std::string_view word) {
  return std::find(std::begin(kDenials), std::end(kDenials), word) !=
         std::end(kDenials);
}

std::string Digits(int number, int size) {
  std::string text = std::to_string(number);
  while (static_cast<int>(text.size()) < size) text.insert(0, 1, '0');
  return text;
}

// Such as "1 Jan".
std::string DayAndMonth(Day day) {
  return std::to_string(static_cast<unsigned>(day.day())) + " " +
         std::string(SpokenNames()
                         .short_months[static_cast<unsigned>(day.month()) - 1]);
}

std::string WithTime(std::string text, const Due& due) {
  if (due.time) text += ", " + WriteTime(*due.time);
  return text;
}

}  // namespace

Moment Now() {
  return MomentOf(std::time(nullptr));
}

Moment MomentOf(std::time_t at) {
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &at);
#else
  localtime_r(&at, &local);
#endif
  return {std::chrono::year(local.tm_year + 1900) / (local.tm_mon + 1) /
              local.tm_mday,
          DayTime(local.tm_hour * 60 + local.tm_min)};
}

Day AddDays(Day day, int count) {
  return Day(sys_days(day) + days(count));
}

Day AddMonths(Day day, int count) {
  const auto month = day.year() / day.month() + std::chrono::months(count);
  const Day there = month / day.day();
  return there.ok() ? there : LastOf(month);
}

int DaysBetween(Day from, Day to) {
  return static_cast<int>((sys_days(to) - sys_days(from)).count());
}

int WeekdayOf(Day day) {
  return static_cast<int>(std::chrono::weekday(sys_days(day)).iso_encoding()) -
         1;
}

std::optional<Day> ReadDay(std::string_view text) {
  if (text.size() != 10 || text[4] != '-' || text[7] != '-') {
    return std::nullopt;
  }
  const auto year = ReadNumber(text.substr(0, 4), 4);
  const auto month = ReadNumber(text.substr(5, 2), 2);
  const auto number = ReadNumber(text.substr(8, 2), 2);
  if (!year || !month || !number) return std::nullopt;
  const Day day = std::chrono::year(*year) / *month / *number;
  return day.ok() ? std::optional(day) : std::nullopt;
}

std::optional<DayTime> ReadTime(std::string_view text) {
  if (text.size() != 5 || text[2] != ':') return std::nullopt;
  const auto hour = ReadNumber(text.substr(0, 2), 2);
  const auto minute = ReadNumber(text.substr(3, 2), 2);
  if (!hour || !minute || *hour > 23 || *minute > 59) return std::nullopt;
  return DayTime(*hour * 60 + *minute);
}

std::string WriteDay(Day day) {
  return Digits(static_cast<int>(day.year()), 4) + "-" +
         Digits(static_cast<int>(static_cast<unsigned>(day.month())), 2) + "-" +
         Digits(static_cast<int>(static_cast<unsigned>(day.day())), 2);
}

std::string WriteTime(DayTime time) {
  const int minutes = static_cast<int>(time.count());
  return Digits(minutes / 60, 2) + ":" + Digits(minutes % 60, 2);
}

Due Phrase::When(const Moment& now, const std::optional<Due>& before) const {
  Due due{now.day, time};
  if (day) {
    due.day = *day;
  } else if (before) {
    due.day = before->day;
  } else if (time && *time <= now.time) {
    due.day = AddDays(now.day, 1);
  }
  if (before) due.reminds = RemindsFor(due, before->reminds);
  return due;
}

std::optional<Phrase> ReadPhrase(std::string_view text, const Moment& now) {
  const auto words = WordsOf(text);
  if (words.empty() || words.size() > kMostWords) return std::nullopt;
  if (const auto reading = ReadWords(words, now)) {
    if (reading->phrase.repeat) return std::nullopt;
    return reading->phrase;
  }
  const auto day = ReadFigures(words[0].text, now);
  if (!day) return std::nullopt;
  if (words.size() == 1) return Phrase{day, std::nullopt};
  const auto rest = ReadWords(std::span(words).subspan(1), now);
  if (!rest || rest->phrase.day || rest->phrase.repeat) return std::nullopt;
  return Phrase{day, rest->phrase.time};
}

std::optional<TypedDate> DateAtEnd(std::string_view text, const Moment& now) {
  const auto words = WordsOf(text);
  const std::size_t first =
      words.size() > kMostWords ? words.size() - kMostWords : 0;
  for (std::size_t i = first; i < words.size(); ++i) {
    const auto reading = ReadWords(std::span(words).subspan(i), now);
    if (!reading) continue;
    // Something has to be left to do, and a shorter one would leave a part of
    // this one behind.
    if (i == 0 || reading->doubtful || Denies(words[i - 1].text))
      return std::nullopt;
    // "every friday 14 jan" says two things.
    for (std::size_t j = first; j < i; ++j) {
      const auto other = ReadWords(std::span(words).subspan(j, i - j), now);
      if (other && other->phrase.repeat) return std::nullopt;
    }
    return TypedDate{words[i].begin, reading->phrase};
  }
  return std::nullopt;
}

std::string ShortDay(Day day) {
  return std::string(
             SpokenNames()
                 .short_days[static_cast<std::size_t>(WeekdayOf(day))]) +
         " " + DayAndMonth(day);
}

std::string DateLabel(const Due& due, const Moment& now, bool done) {
  const int ahead = DaysBetween(now.day, due.day);
  if (ahead == 0) return WithTime(Tr("Today"), due);
  if (ahead == 1) return WithTime(Tr("Tomorrow"), due);
  const auto year = " " + std::to_string(static_cast<int>(due.day.year()));
  if (ahead < 0) {
    const auto day = DayAndMonth(due.day) + (ahead < -kFar ? year : "");
    return WithTime(done ? day : Tr("Overdue {0}", day), due);
  }
  return WithTime(ShortDay(due.day) + (ahead > kFar ? year : ""), due);
}

std::string FullDate(const Due& due) {
  return WithTime(ShortDay(due.day) + " " +
                      std::to_string(static_cast<int>(due.day.year())),
                  due);
}

std::string WithRemind(std::string date, const Due& due) {
  if (!due.reminds.empty()) date += ", " + RemindName(due.reminds);
  return date;
}

namespace {

// Whether it means something without an hour.
bool IsDays(std::chrono::minutes amount) {
  return amount.count() > 0 &&
         amount % std::chrono::days(1) == std::chrono::minutes(0);
}

}  // namespace

Reminds RemindsFor(const Due& due, Reminds reminds) {
  if (!due.time) {
    std::erase_if(reminds, [](const Remind& one) {
      return one.kind == Remind::Kind::kBefore && !IsDays(one.amount);
    });
  }
  return reminds;
}

Instant InstantOf(Day day, DayTime time) {
  const auto count = [&](std::chrono::minutes later) {
    std::tm local{};
    local.tm_year = static_cast<int>(day.year()) - 1900;
    local.tm_mon = static_cast<int>(static_cast<unsigned>(day.month())) - 1;
    local.tm_mday = static_cast<int>(static_cast<unsigned>(day.day()));
    local.tm_min = static_cast<int>((time + later).count());
    // Whether it is summer time is for the zone to say.
    local.tm_isdst = -1;
    return std::mktime(&local);
  };
  auto seconds = count({});
  // Android refuses an hour that summer time skips; others take the next one.
  if (seconds == -1) seconds = count(std::chrono::hours(1));
  return std::chrono::floor<std::chrono::minutes>(
      std::chrono::system_clock::from_time_t(seconds));
}

Moment MomentOf(Instant instant) {
  const std::time_t time = std::chrono::system_clock::to_time_t(instant);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &time);
#else
  localtime_r(&time, &local);
#endif
  return {Day(std::chrono::year(local.tm_year + 1900),
              std::chrono::month(static_cast<unsigned>(local.tm_mon + 1)),
              std::chrono::day(static_cast<unsigned>(local.tm_mday))),
          DayTime(local.tm_hour * 60 + local.tm_min)};
}

std::vector<Instant> RemindsAt(const Due& due) {
  std::vector<Instant> all;
  if (due.reminds.empty() && due.time) {
    all.push_back(InstantOf(due.day, *due.time));
  }
  for (const Remind& one : due.reminds) {
    if (one.kind == Remind::Kind::kAt) {
      all.push_back(InstantOf(due.day, one.amount));
    } else if (one.kind == Remind::Kind::kBefore &&
               (due.time || IsDays(one.amount))) {
      // Days are those of the calendar, and hours those of a clock.
      const auto days =
          std::chrono::duration_cast<std::chrono::days>(one.amount);
      const Day day = AddDays(due.day, -static_cast<int>(days.count()));
      all.push_back(InstantOf(day, due.time.value_or(kMorning)) -
                    (one.amount - days));
    }
  }
  std::sort(all.begin(), all.end());
  all.erase(std::unique(all.begin(), all.end()), all.end());
  return all;
}

std::string LongDay(Day day) {
  std::string name(
      SpokenNames().shown_days[static_cast<std::size_t>(WeekdayOf(day))]);
  name[0] = static_cast<char>(name[0] - 'a' + 'A');
  return name + " " + std::to_string(static_cast<unsigned>(day.day())) +
         (Spoken() == Language::kSpanish ? " de " : " ") +
         std::string(
             SpokenNames().months[static_cast<unsigned>(day.month()) - 1]);
}

std::string MonthName(Day day) {
  return std::string(
             SpokenNames().months[static_cast<unsigned>(day.month()) - 1]) +
         " " + std::to_string(static_cast<int>(day.year()));
}

std::string WeekdayLetters(int index) {
  return std::string(SpokenNames().letters[static_cast<std::size_t>(index)]);
}

}  // namespace mandua
