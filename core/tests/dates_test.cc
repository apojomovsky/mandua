#include "mandua/dates.h"

#include <chrono>
#include <optional>
#include <string>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "mandua/language.h"
#include "mandua/repeat.h"

namespace {

using mandua::AddDays;
using mandua::AddMonths;
using mandua::DateAtEnd;
using mandua::DateLabel;
using mandua::DayTime;
using mandua::Due;
using mandua::FullDate;
using mandua::Moment;
using mandua::ReadDay;
using mandua::ReadPhrase;
using mandua::ReadTime;
using mandua::WriteDay;
using mandua::WriteTime;

// A Tuesday.
const Moment kNow{*ReadDay("2026-12-29"), DayTime(10 * 60)};

std::string Written(const Due& due) {
  return WriteDay(due.day) + (due.time ? " " + WriteTime(*due.time) : "");
}

// What the field of the dialog understands.
std::string Field(std::string_view text, const Moment& now = kNow) {
  const auto phrase = ReadPhrase(text, now);
  return phrase ? Written(phrase->When(now)) : "";
}

// What is noticed while a task is typed, after a line for the rest of it.
std::string Typed(std::string_view text, const Moment& now = kNow) {
  const auto typed = DateAtEnd(text, now);
  if (!typed) return "";
  return std::string(text.substr(0, typed->begin)) + "| " +
         Written(typed->phrase.When(now)) +
         (typed->phrase.repeat
              ? " " + mandua::WriteRepeat(*typed->phrase.repeat)
              : "");
}

// Speaks Spanish for as long as it lives.
class InSpanish {
 public:
  InSpanish() { mandua::Speak("es"); }
  ~InSpanish() { mandua::Speak("en"); }
  InSpanish(const InSpanish&) = delete;
  InSpanish& operator=(const InSpanish&) = delete;
};

}  // namespace

TEST_CASE("dates: days and times are read and written") {
  CHECK(WriteDay(*ReadDay("2027-01-31")) == "2027-01-31");
  CHECK(WriteTime(*ReadTime("09:05")) == "09:05");
  for (const auto* wrong : {"2027-02-29", "2027-13-01", "2027-1-1", "soon", "",
                            "2027-01-011", "2027/01/01"}) {
    CAPTURE(wrong);
    CHECK_FALSE(ReadDay(wrong));
  }
  for (const auto* wrong : {"24:00", "9:00", "12:60", "", "12-30", "ab:cd"}) {
    CAPTURE(wrong);
    CHECK_FALSE(ReadTime(wrong));
  }
  CHECK(ReadDay("2028-02-29"));
}

TEST_CASE("dates: counting goes over months and years") {
  const auto day = *ReadDay("2027-01-31");
  CHECK(WriteDay(AddDays(day, 1)) == "2027-02-01");
  CHECK(WriteDay(AddDays(day, -31)) == "2026-12-31");
  CHECK(WriteDay(AddMonths(day, 1)) == "2027-02-28");
  CHECK(WriteDay(AddMonths(day, 13)) == "2028-02-29");
  CHECK(mandua::DaysBetween(day, *ReadDay("2027-03-01")) == 29);
  CHECK(mandua::WeekdayOf(kNow.day) == 1);
}

TEST_CASE("dates: the field understands what people write") {
  const std::pair<const char*, const char*> table[] = {
      {"today", "2026-12-29"},
      {"Tomorrow", "2026-12-30"},
      {"tomorrow 9pm", "2026-12-30 21:00"},
      {"9pm tomorrow", "2026-12-30 21:00"},
      {"fri 9pm", "2027-01-01 21:00"},
      {"friday at 9", "2027-01-01 09:00"},
      {"friday, 9:30 pm", "2027-01-01 21:30"},
      {"tuesday", "2027-01-05"},
      {"next friday", "2027-01-08"},
      {"this friday", "2027-01-01"},
      {"this weekend", "2027-01-02"},
      {"next week", "2027-01-04"},
      {"next month", "2027-01-29"},
      {"in 3 days", "2027-01-01"},
      {"in a week", "2027-01-05"},
      {"in two months", "2027-02-28"},
      {"in 15 hours", "2026-12-30 01:00"},
      {"in 30 minutes", "2026-12-29 10:30"},
      {"14 jan", "2027-01-14"},
      {"Jan 14th", "2027-01-14"},
      {"14th of january 2028", "2028-01-14"},
      {"29 dec", "2026-12-29"},
      {"28 dec", "2027-12-28"},
      {"29 feb", "2028-02-29"},
      {"2027-03-04 21:00", "2027-03-04 21:00"},
      {"9pm", "2026-12-29 21:00"},
      {"9am", "2026-12-30 09:00"},
      {"12am", "2026-12-30 00:00"},
      {"noon", "2026-12-29 12:00"},
      {"21:00", "2026-12-29 21:00"},
      {"sun", "2027-01-03"},
      {"14/1", "2027-01-14"},
      {"1/14", "2027-01-14"},
      {"14/1/27 8pm", "2027-01-14 20:00"},
      {"30", "2026-12-30"},
      {"5", "2027-01-05"},
  };
  for (const auto& [text, date] : table) {
    CAPTURE(text);
    CHECK(Field(text) == date);
  }
}

TEST_CASE("dates: the field refuses what is no date") {
  for (const auto* text :
       {"", "soon", "30 feb", "30 feb 2027", "32", "13pm", "25:00", "9:75",
        "friday saturday", "in days", "14 jan 15 feb", "14/1/2/3", "0", "next",
        "9pm 8pm", "friday or so"}) {
    CAPTURE(text);
    CHECK(Field(text).empty());
  }
}

TEST_CASE("dates: the end of a task is noticed") {
  const std::pair<const char*, const char*> table[] = {
      {"Pay rent friday 9pm", "Pay rent | 2027-01-01 21:00"},
      {"Pay rent on friday", "Pay rent | 2027-01-01"},
      {"Pay rent tomorrow", "Pay rent | 2026-12-30"},
      {"Pay rent 9pm", "Pay rent | 2026-12-29 21:00"},
      {"Pay rent at 21:00", "Pay rent | 2026-12-29 21:00"},
      {"Pay rent sun 9pm", "Pay rent | 2027-01-03 21:00"},
      {"Pay rent 14 january", "Pay rent | 2027-01-14"},
      {"Move room 5 friday", "Move room 5 | 2027-01-01"},
      {"Llamar a mamá tomorrow", "Llamar a mamá | 2026-12-30"},
      {"Rest the day after tomorrow", "Rest | 2026-12-31"},
  };
  for (const auto& [text, date] : table) {
    CAPTURE(text);
    CHECK(Typed(text) == date);
  }
}

TEST_CASE("dates: words that only look like dates are left alone") {
  for (const auto* text : {"Read the Monday report",
                           "Watch the sun",
                           "Buy what Ana sat",
                           "Ask if I may",
                           "Eat 1/2",
                           "Buy eggs 12",
                           "friday",
                           "tomorrow 9pm",
                           "Read what came last friday",
                           "Wait until friday",
                           "Finish the plan for monday",
                           "Look at 9",
                           "Be at 21",
                           "Set the clock to 21:00",
                           "Read room 21:00",
                           "Pay rent friday evening",
                           "See chapter 3",
                           "Sleep 8h",
                           "Run 5 h",
                           "Let them vie",
                           "Llamar el vie",
                           "Correr por la mañana"}) {
    CAPTURE(text);
    CHECK(Typed(text).empty());
  }
}

TEST_CASE("dates: Spanish is understood when it is spoken") {
  const InSpanish spanish;
  const std::pair<const char*, const char*> table[] = {
      {"hoy", "2026-12-29"},
      {"mañana", "2026-12-30"},
      {"MAÑANA 21:00", "2026-12-30 21:00"},
      {"pasado mañana", "2026-12-31"},
      {"viernes 9pm", "2027-01-01 21:00"},
      {"el viernes a las 9 de la noche", "2027-01-01 21:00"},
      {"miércoles", "2026-12-30"},
      {"miercoles", "2026-12-30"},
      {"sabado", "2027-01-02"},
      {"sábado", "2027-01-02"},
      {"mié", "2026-12-30"},
      {"sabado", "2027-01-02"},
      {"en 3 días", "2027-01-01"},
      {"en una semana", "2027-01-05"},
      {"14 de enero", "2027-01-14"},
      {"14 ene", "2027-01-14"},
      {"14 de enero de 2028", "2028-01-14"},
      {"la semana que viene", "2027-01-04"},
      {"próximo viernes", "2027-01-08"},
      {"viernes que viene", "2027-01-08"},
      {"este fin de semana", "2027-01-02"},
      {"al mediodía", "2026-12-29 12:00"},
      {"a las 21", "2026-12-29 21:00"},
      {"friday 9pm", "2027-01-01 21:00"},
  };
  for (const auto& [text, date] : table) {
    CAPTURE(text);
    CHECK(Field(text) == date);
  }
  CHECK(Typed("Pagar el alquiler el viernes 9pm") ==
        "Pagar el alquiler | 2027-01-01 21:00");
  CHECK(Typed("Comprar leche para mañana") == "Comprar leche | 2026-12-30");
  CHECK(Typed("Llamar a Ana mañana a las 9") ==
        "Llamar a Ana | 2026-12-30 09:00");
  for (const auto* text :
       {"Correr por la mañana", "Mirar el mar", "Esperar hasta el viernes",
        "Leer el informe del lunes", "mañana", "Leer el libro 3"}) {
    CAPTURE(text);
    CHECK(Typed(text).empty());
  }
}

TEST_CASE("dates: both languages are understood whatever the app speaks") {
  const auto check = [] {
    CHECK(Typed("Pay rent friday 9pm") == "Pay rent | 2027-01-01 21:00");
    CHECK(Typed("Regar mañana") == "Regar | 2026-12-30");
    CHECK(Typed("Pagar el viernes a las 9 de la noche") ==
          "Pagar | 2027-01-01 21:00");
    CHECK(Typed("Call Ana en 3 días") == "Call Ana | 2027-01-01");
    CHECK(Typed("Pagar vie 9pm") == "Pagar | 2027-01-01 21:00");
    CHECK(Typed("Reunión mañana 9h") == "Reunión | 2026-12-30 09:00");
    CHECK(Field("14 de enero") == "2027-01-14");
    CHECK(Field("january 14") == "2027-01-14");
    CHECK(Field("vie") == "2027-01-01");
  };
  check();
  const InSpanish spanish;
  check();
}

TEST_CASE("dates: how a task repeats is noticed too, in both languages") {
  // It is a Tuesday, at 10:00.
  const std::pair<const char*, const char*> table[] = {
      {"every day", "2026-12-29 every:day"},
      {"daily", "2026-12-29 every:day"},
      {"every day at 9am", "2026-12-30 09:00 every:day"},
      {"every day 9pm", "2026-12-29 21:00 every:day"},
      {"9pm every day", "2026-12-29 21:00 every:day"},
      {"every friday", "2027-01-01 every:week"},
      {"every friday 9pm", "2027-01-01 21:00 every:week"},
      {"every fri", "2027-01-01 every:week"},
      {"every sun", "2027-01-03 every:week"},
      {"each tuesday", "2026-12-29 every:week"},
      {"every tuesday 9am", "2027-01-05 09:00 every:week"},
      {"every other friday", "2027-01-01 every:2weeks"},
      {"every other day", "2026-12-29 every:2days"},
      {"every 2 weeks", "2026-12-29 every:2weeks"},
      {"every three months", "2026-12-29 every:3months"},
      {"friday every 2 weeks", "2027-01-01 every:2weeks"},
      {"every 2 weeks on friday", "2027-01-01 every:2weeks"},
      {"every month", "2026-12-29 every:month"},
      {"every month on the 14th", "2027-01-14 every:month"},
      {"on the 31st of every month", "2026-12-31 every:month"},
      {"every month on the 29th at 9am", "2027-01-29 09:00 every:month"},
      {"every year", "2026-12-29 every:year"},
      {"every 14 jan", "2027-01-14 every:year"},
      {"every january 14", "2027-01-14 every:year"},
      {"cada día", "2026-12-29 every:day"},
      {"todos los días a las 9 de la noche", "2026-12-29 21:00 every:day"},
      {"cada viernes", "2027-01-01 every:week"},
      {"todos los viernes 9pm", "2027-01-01 21:00 every:week"},
      {"todos los sábados", "2027-01-02 every:week"},
      {"todas las semanas", "2026-12-29 every:week"},
      {"cada dos semanas", "2026-12-29 every:2weeks"},
      {"viernes por medio", "2027-01-01 every:2weeks"},
      {"día por medio", "2026-12-29 every:2days"},
      {"dia por medio", "2026-12-29 every:2days"},
      {"dia de por medio", "2026-12-29 every:2days"},
      {"día de por medio 9pm", "2026-12-29 21:00 every:2days"},
      {"semana de por medio", "2026-12-29 every:2weeks"},
      {"viernes de por medio", "2027-01-01 every:2weeks"},
      {"cada mes el 14", "2027-01-14 every:month"},
      {"el 14 de cada mes", "2027-01-14 every:month"},
      {"el día 14 de cada mes a las 9 de la noche",
       "2027-01-14 21:00 every:month"},
      {"todos los años", "2026-12-29 every:year"},
      {"cada 14 de enero", "2027-01-14 every:year"},
      {"mensualmente", "2026-12-29 every:month"},
  };
  const auto check = [&table] {
    for (const auto& [text, date] : table) {
      CAPTURE(text);
      CHECK(Typed("Water it " + std::string(text)) ==
            "Water it | " + std::string(date));
    }
  };
  check();
  // The field for a date has no place for it.
  CHECK(Field("every friday").empty());
  for (const auto* text :
       {"every friday", "Work every weekday", "Work every weekday 9am",
        "Run every morning 7am", "Pay every first monday",
        "Meet every friday and monday", "Meet every friday 14 jan",
        "Not every day", "Wait for every friday", "Read the daily",
        "Do it every 0 days", "Do it every 2 fridays", "Thank everyone",
        "Regar cada tanto", "Leer cada 3", "Casi todos los días"}) {
    CAPTURE(text);
    CHECK(Typed(text).empty());
  }
  const InSpanish spanish;
  check();
}

TEST_CASE("dates: a time alone keeps the day there was") {
  const auto phrase = ReadPhrase("9pm", kNow);
  REQUIRE(phrase);
  const Due before{*ReadDay("2027-05-01"), DayTime(60)};
  CHECK(Written(phrase->When(kNow, before)) == "2027-05-01 21:00");
}

TEST_CASE("dates: midnight and the end of a year") {
  const Moment last{*ReadDay("2026-12-31"), DayTime(23 * 60 + 59)};
  CHECK(Field("tomorrow", last) == "2027-01-01");
  CHECK(Field("in 1 minute", last) == "2027-01-01 00:00");
  CHECK(Field("23:59", last) == "2027-01-01 23:59");
  CHECK(Field("1 jan", last) == "2027-01-01");
  const Moment first{*ReadDay("2027-01-01"), DayTime(0)};
  CHECK(Field("today", first) == "2027-01-01");
  CHECK(Field("00:00", first) == "2027-01-02 00:00");
}

TEST_CASE("dates: weekends are the same one on their own days") {
  const Moment saturday{*ReadDay("2027-01-02"), DayTime(0)};
  const Moment sunday{*ReadDay("2027-01-03"), DayTime(0)};
  CHECK(Field("this weekend", saturday) == "2027-01-02");
  CHECK(Field("this weekend", sunday) == "2027-01-03");
  CHECK(Field("next week", sunday) == "2027-01-04");
}

TEST_CASE("dates: labels are seen from today") {
  const auto label = [](const char* day, bool done = false,
                        std::optional<DayTime> time = std::nullopt) {
    return DateLabel({*ReadDay(day), time}, kNow, done);
  };
  CHECK(label("2026-12-29") == "Today");
  CHECK(label("2026-12-29", false, DayTime(21 * 60)) == "Today, 21:00");
  CHECK(label("2026-12-30") == "Tomorrow");
  CHECK(label("2026-12-27") == "Overdue 27 Dec");
  CHECK(label("2026-12-27", true) == "27 Dec");
  CHECK(label("2025-12-27") == "Overdue 27 Dec 2025");
  CHECK(label("2027-01-01") == "Fri 1 Jan");
  CHECK(label("2027-12-31") == "Fri 31 Dec 2027");
  CHECK(FullDate({*ReadDay("2027-01-01"), DayTime(21 * 60)}) ==
        "Fri 1 Jan 2027, 21:00");
  CHECK(mandua::LongDay(*ReadDay("2026-12-28")) == "Monday 28 December");
  const InSpanish spanish;
  CHECK(mandua::LongDay(*ReadDay("2026-12-28")) == "Lunes 28 de diciembre");
  CHECK(mandua::LongDay(*ReadDay("2026-12-30")) == "Miércoles 30 de diciembre");
  CHECK(mandua::LongDay(*ReadDay("2027-01-02")) == "Sábado 2 de enero");
  CHECK(label("2026-12-30") == "Mañana");
  CHECK(label("2027-01-02") == "sáb 2 ene");
  CHECK(mandua::MonthName(kNow.day) == "diciembre 2026");
  CHECK(mandua::WeekdayLetters(2) == "mi");
}
