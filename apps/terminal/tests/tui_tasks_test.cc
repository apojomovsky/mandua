#include <string>

#include <catch2/catch_test_macros.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/screen/screen.hpp>

#include "mandua/dates.h"

#include "bench.h"
#include "terminal/tui.h"

namespace mandua::testing {

namespace {

std::string DueIn(int days) {
  return "due:" + WriteDay(AddDays(Now().day, days));
}

std::string LabelIn(int days) {
  return DateLabel({AddDays(Now().day, days)}, Now());
}

// Tells how the first letter of a text is drawn.
ftxui::Pixel Drawn(const Bench& bench, const std::string& text) {
  const auto at = Where(bench, text);
  return bench.Frame().PixelAt(at.x, at.y);
}

}  // namespace

TEST_CASE("tasks: a date is drawn as a label unless the cursor is in it") {
  Bench bench("top\n- [ ] Rent " + DueIn(0) + " at:21:00\n- [ ] Late " +
              DueIn(-400) + "\n- [x] Done " + DueIn(-400) + "\n");
  CHECK(bench.Screen()[1] == "☐ Rent Today, 21:00");
  CHECK(bench.Screen()[2].starts_with("☐ Late Overdue "));
  CHECK(bench.Screen()[3].find("Overdue") == std::string::npos);
  CHECK(Drawn(bench, "Overdue").foreground_color == Colours().overdue);
  CHECK(Drawn(bench, "Today, 21").foreground_color == Colours().date);

  // At its end the label stays; one step into the words shows them.
  bench.Press(Event::ArrowDown).Press(Event::End);
  CHECK(bench.Screen()[1].ends_with("Today, 21:00"));
  bench.Press(Event::ArrowLeft);
  CHECK(Says(bench, "at:21:00"));
  Type(bench.tui, "0");
  bench.Press(Event::Backspace);
  CHECK(bench.Saved().find("at:21:00\n") != std::string::npos);
}

TEST_CASE("tasks: ticking one that repeats moves it") {
  const std::string source = "- [ ] Rent " + DueIn(0) + " every:day\nend\n";
  Bench bench(source);
  bench.Press(kCtrlEnd);
  CHECK(bench.Screen()[0] == "☐ Rent Today, every day");
  Click(bench, "☐ Rent");
  CHECK(bench.Saved() == "- [ ] Rent " + DueIn(1) + " every:day\nend\n");
  CHECK(bench.Screen()[0] == "☐ Rent Tomorrow, every day");
  CHECK(Says(bench, "Done. Next: Tomorrow"));
  bench.Press(Event::CtrlZ);
  CHECK(bench.Saved() == source);
  // The same with keys.
  bench.Press(kCtrlHome).Press(Event::CtrlT);
  Type(bench.tui, "x");
  CHECK(bench.Saved() == "- [ ] Rent " + DueIn(1) + " every:day\nend\n");
}

TEST_CASE("tasks: how one repeats can be typed, in Spanish too") {
  Bench bench("");
  Type(bench.tui, "- [ ] Regar pasado mañana todos los días");
  CHECK(Says(bench, ", every day"));
  bench.Press(Event::Return);
  CHECK(bench.Saved() == "- [ ] Regar " + DueIn(2) + " every:day\n- [ ] ");
  bench.Press(Event::CtrlZ);
  CHECK(bench.Saved().find("todos los días") != std::string::npos);
}

TEST_CASE("tasks: the form sets, moves and removes a date") {
  Bench bench("Pay rent\nother\n");
  bench.Press(Event::CtrlE);
  CHECK(Says(bench, "This weekend"));
  bench.Press(Event::Return);
  CHECK(bench.Saved() == "- [ ] Pay rent " + DueIn(0) + "\nother\n");
  bench.Press(Event::CtrlE).Press(Event::ArrowDown).Press(Event::Return);
  CHECK(bench.Saved() == "- [ ] Pay rent " + DueIn(1) + "\nother\n");
  // Typing filters, and understands dates.
  bench.Press(Event::CtrlE);
  Type(bench.tui, "in 3 days 9pm");
  bench.Press(Event::Return);
  CHECK(bench.Saved() == "- [ ] Pay rent " + DueIn(3) + " at:21:00\nother\n");
  // The time is kept, and can be changed alone.
  bench.Press(Event::CtrlE).Press(Event::TabReverse, 2);
  bench.Press(Event::Backspace, 5);
  Type(bench.tui, "8:30");
  bench.Press(Event::Return);
  CHECK(bench.Saved() == "- [ ] Pay rent " + DueIn(3) + " at:08:30\nother\n");
  // What is not a time is not accepted.
  bench.Press(Event::CtrlE).Press(Event::TabReverse, 2);
  Type(bench.tui, "x");
  bench.Press(Event::Return);
  CHECK(Says(bench, "Time"));
  bench.Press(Event::Escape);
  CHECK(!Says(bench, "This weekend"));
  bench.Press(Event::CtrlE).Press(Event::Delete);
  CHECK(bench.Saved() == "- [ ] Pay rent\nother\n");
  bench.Press(Event::CtrlZ, 5);
  CHECK(bench.Saved() == "Pay rent\nother\n");
  // A new line after dating one leaves the date where it was put.
  bench.Press(Event::End).Press(Event::CtrlE).Press(Event::Return);
  bench.Press(Event::Return);
  CHECK(bench.Saved() == "- [ ] Pay rent " + DueIn(0) + "\n- [ ] \nother\n");
}

TEST_CASE("tasks: the calendar works with keys and with the mouse") {
  Bench bench("- [ ] a " + DueIn(0) + "\n");
  bench.Press(Event::CtrlE).Press(Event::Tab).Press(Event::ArrowRight);
  bench.Press(Event::ArrowDown).Press(Event::Return);
  CHECK(bench.Saved() == "- [ ] a " + DueIn(8) + "\n");

  // The label opens the form; a click on a row answers it.
  bench.Press(kCtrlHome);
  Click(bench, LabelIn(8));
  CHECK(Says(bench, "This weekend"));
  Click(bench, "Tomorrow");
  CHECK(bench.Saved() == "- [ ] a " + DueIn(1) + "\n");
  // On the next page, the third row has days of that month only.
  bench.Press(Event::CtrlE);
  Click(bench, " > ");
  auto at = Where(bench, WeekdayLetters(0) + " " + WeekdayLetters(1));
  at.y += 3;
  // An hour may follow, so a click only chooses the day.
  Click(bench, at);
  CHECK(Says(bench, "This weekend"));
  Click(bench, "18:00");
  Click(bench, at);
  Click(bench, "18:00");
  Click(bench, "13:00");
  CHECK(Says(bench, ", 13:00"));
  Click(bench, "Set Date");
  const auto saved = bench.Saved();
  const auto due = ReadDay(saved.substr(saved.find("due:") + 4, 10));
  REQUIRE(due);
  CHECK(due->month() == AddMonths(AddDays(Now().day, 1), 1).month());
  CHECK(WeekdayOf(*due) == 0);
  CHECK(saved.find(" at:13:00\n") != std::string::npos);
  // A second click on a day sets it.
  bench.Press(Event::CtrlE);
  Click(bench, " > ");
  Click(bench, at);
  Click(bench, at);
  CHECK(!Says(bench, "This weekend"));
  // The usual hours with keys.
  bench.Press(Event::CtrlE).Press(Event::TabReverse, 2);
  bench.Press(Event::ArrowDown).Press(Event::Return);
  CHECK(bench.Saved().find(" at:18:00\n") != std::string::npos);
  bench.Press(Event::CtrlZ);
  // A click outside changes nothing.
  const auto kept = bench.Saved();
  bench.Press(Event::CtrlE);
  Click(bench, Pointer{1, 18});
  CHECK(!Says(bench, "This weekend"));
  CHECK(bench.Saved() == kept);
}

TEST_CASE("tasks: the form says when to remind, with keys and the mouse") {
  Bench bench("- [ ] a " + DueIn(1) + "\n");
  bench.Press(Event::CtrlE);
  CHECK(Says(bench, "At 09:00"));
  bench.Press(Event::TabReverse).Press(Event::Character(' '));
  CHECK(Says(bench, ", reminds at 09:00"));
  bench.Press(Event::Return);
  CHECK(bench.Saved() == "- [ ] a " + DueIn(1) + " remind:09:00\n");
  bench.Press(Event::CtrlE);
  Click(bench, "18:00");
  CHECK(Says(bench, "At the time"));
  Click(bench, "1 hour");
  CHECK(Says(bench, "2 reminders"));
  // Space chooses, and the arrows only move.
  bench.Press(Event::ArrowRight).Press(Event::Character(' '));
  CHECK(Says(bench, "3 reminders"));
  Click(bench, "Set Date");
  CHECK(bench.Saved() == "- [ ] a " + DueIn(1) + " at:18:00 remind:0m,1h,1d\n");
  // Without a date there is nothing to choose, nor to go to.
  bench.Press(Event::CtrlE);
  Type(bench.tui, "no date");
  CHECK(!Says(bench, "At the time"));
  bench.Press(Event::TabReverse).Press(Event::ArrowDown);
  CHECK(bench.Press(Event::Escape).Saved().find("remind:0m,1h") !=
        std::string::npos);
}

TEST_CASE("tasks: a reminder of any length, with keys and the mouse") {
  Bench bench("- [ ] a " + DueIn(1) + " at:18:00\n");
  bench.Press(Event::CtrlE).Press(Event::TabReverse);
  for (int i = 0; i < 9; ++i) bench.Press(Event::ArrowRight);
  bench.Press(Event::Character(' '));
  CHECK(Says(bench, "minutes hours days weeks before"));
  // The first digit takes the place of what was there.
  Type(bench.tui, "46x");
  bench.Press(Event::ArrowDown).Press(Event::Return);
  CHECK(!Says(bench, "weeks"));
  CHECK(Says(bench, "2 reminders"));
  Click(bench, "Add...");
  Type(bench.tui, "3");
  Click(bench, "weeks");
  Click(bench, " Add ");
  CHECK(Says(bench, "3 reminders"));
  // One that is left says nothing, and one that is there is set.
  Click(bench, "Add...");
  bench.Press(Event::Escape);
  CHECK(!Says(bench, "weeks before"));
  Click(bench, "Add...");
  Type(bench.tui, "2");
  bench.Press(Event::ArrowRight);
  Click(bench, "Set Date");
  CHECK(bench.Saved() ==
        "- [ ] a " + DueIn(1) + " at:18:00 remind:0m,45m,2h,3w\n");
}

TEST_CASE("tasks: a narrow terminal has the form without the calendar") {
  Bench bench("- [ ] a\n");
  bench.Press(Event::CtrlE);
  auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(59),
                                      ftxui::Dimension::Fixed(20));
  const auto draw = [&] {
    screen.Clear();
    ftxui::Render(screen, bench.tui->Render());
    return Plain(screen);
  };
  // It learns its size when it is first drawn.
  draw();
  CHECK(draw().find("This weekend") != std::string::npos);
  CHECK(draw().find(MonthName(Now().day)) == std::string::npos);
  // The time is next to the list then.
  bench.Press(Event::Tab);
  for (const char letter : std::string("9pm")) {
    bench.tui->OnEvent(Event::Character(letter));
  }
  bench.Press(Event::Return);
  // An hour that is over today is that of tomorrow.
  const int days = Now().time < std::chrono::hours(21) ? 0 : 1;
  CHECK(bench.Saved() == "- [ ] a " + DueIn(days) + " at:21:00\n");
}

TEST_CASE("tasks: words become a date on leaving the line, once") {
  Bench bench("");
  Type(bench.tui, "- [ ] Rent tomorrow 9pm");
  CHECK(Drawn(bench, "tomorrow").underlined);
  CHECK(Says(bench, "→ " + DateLabel({AddDays(Now().day, 1), DayTime(21 * 60)},
                                     Now())));
  CHECK(bench.Saved() == "- [ ] Rent tomorrow 9pm");
  bench.Press(Event::Return);
  CHECK(bench.Saved() == "- [ ] Rent " + DueIn(1) + " at:21:00\n- [ ] ");
  // Undone, they are left alone.
  bench.Press(Event::CtrlZ);
  CHECK(bench.Saved() == "- [ ] Rent tomorrow 9pm\n- [ ] ");
  bench.Press(Event::ArrowUp).Press(Event::ArrowDown);
  CHECK(bench.Saved() == "- [ ] Rent tomorrow 9pm\n- [ ] ");
}

TEST_CASE("tasks: words are converted on leaving the note, not when pasted") {
  Bench bench("- [ ] Rent");
  bench.Press(Event::End);
  bench.Paste(" tomorrow");
  bench.Press(Event::Escape, 2);
  CHECK(Disk(bench) == "- [ ] Rent tomorrow");
  bench.Press(Event::Return).Press(Event::End);
  Type(bench.tui, " today");
  bench.Press(Event::Escape, 2);
  CHECK(Disk(bench) == "- [ ] Rent tomorrow " + DueIn(0));
}

TEST_CASE("tasks: Vim undoes a converted date by itself") {
  Bench bench("- [ ] Rent\n", "vim=on\n");
  Type(bench.tui, "A tomorrow");
  bench.Press(Event::Return);
  Type(bench.tui, "Next");
  bench.Press(Event::Escape);
  CHECK(bench.Saved() == "- [ ] Rent " + DueIn(1) + "\n- [ ] Next\n");
  Type(bench.tui, "uu");
  CHECK(bench.Saved() == "- [ ] Rent tomorrow\n- [ ] \n");
  // The form works in Normal mode, and one step undoes it.
  Type(bench.tui, "gg");
  bench.Press(Event::CtrlE).Press(Event::Return);
  CHECK(bench.Saved() == "- [ ] Rent tomorrow " + DueIn(0) + "\n- [ ] \n");
  CHECK(Says(bench, "NORMAL"));
  Type(bench.tui, "u");
  CHECK(bench.Saved() == "- [ ] Rent tomorrow\n- [ ] \n");
}

TEST_CASE("tasks: Today lists, ticks, moves, adds and undoes") {
  const std::string late = "- [ ] Late " + DueIn(-2) + "\n";
  const std::string rent = "- [ ] Rent " + DueIn(0) + "\n";
  const std::string soon = "- [ ] Soon " + DueIn(3) + "\n";
  Bench bench(late + rent + soon);
  bench.Press(Event::Escape, 2);
  CHECK(Says(bench, "Today  2"));
  Type(bench.tui, "g");
  CHECK(Says(bench, "Overdue"));
  CHECK(Says(bench, "☐ Late"));
  CHECK(!Says(bench, "Soon"));

  Type(bench.tui, " ");
  CHECK(Disk(bench) == "- [x] Late " + DueIn(-2) + "\n" + rent + soon);
  CHECK(Says(bench, "☑ Late"));
  CHECK(Says(bench, "Today  1"));
  Type(bench.tui, "u");
  CHECK(Disk(bench) == late + rent + soon);

  Type(bench.tui, "j");
  bench.Press(Event::CtrlE).Press(Event::ArrowDown).Press(Event::Return);
  const std::string moved = "- [ ] Rent " + DueIn(1) + "\n";
  CHECK(Disk(bench) == late + moved + soon);
  bench.Press(Event::CtrlZ);
  CHECK(Disk(bench) == late + rent + soon);

  Type(bench.tui, "a");
  Type(bench.tui, "Call Ana");
  bench.Press(Event::Return);
  CHECK(Disk(bench, "Tasks.md").ends_with("- [ ] Call Ana " + DueIn(0) + "\n"));
  CHECK(Says(bench, "Call Ana"));

  // Enter opens the note at the task, and the next days unfold.
  bench.Press(Event::ArrowDown, 9).Press(Event::Return);
  CHECK(Says(bench, "Soon"));
  bench.Press(Event::ArrowDown, 9).Press(Event::Return);
  Type(bench.tui, "!");
  CHECK(bench.Saved() == late + rent + "- [ ] Soon " + DueIn(3) + "!\n");
}

TEST_CASE("tasks: Today keeps what is being edited, and leaves with Esc") {
  Bench bench("- [ ] Rent " + DueIn(0) + "\nend\n");
  bench.Press(kCtrlEnd);
  Type(bench.tui, "typed");
  bench.Press(Event::CtrlG);
  CHECK(Says(bench, "☐ Rent"));
  Type(bench.tui, " ");
  const std::string ticked = "- [x] Rent " + DueIn(0) + "\nend\ntyped";
  CHECK(Disk(bench) == ticked);
  bench.Press(Event::Escape).Press(Event::Return);
  // The open note took the change, at the same place.
  Type(bench.tui, "!");
  CHECK(bench.Saved() == ticked + "!");
  bench.Press(Event::CtrlZ, 2);
  CHECK(bench.Saved().starts_with("- [ ] Rent"));

  // The key closes it too, and a menu goes back to it.
  bench.Press(Event::CtrlG).Press(Event::F10).Press(Event::Escape);
  CHECK(Says(bench, "a add"));
  bench.Press(Event::CtrlG);
  CHECK(!Says(bench, "a add"));
}

TEST_CASE("tasks: Today works with the mouse") {
  const std::string rest = " " + DueIn(0) + " at:21:00\n";
  Bench bench("- [ ] Rent" + rest);
  bench.Press(Event::Escape, 2);
  Click(bench, "Today  1");
  Click(bench, "☐");
  CHECK(Disk(bench) == "- [x] Rent" + rest);
  Click(bench, "☑");
  CHECK(Disk(bench) == "- [ ] Rent" + rest);
  Click(bench, "21:00");
  Click(bench, "Tomorrow");
  CHECK(Disk(bench) == "- [ ] Rent " + DueIn(1) + " at:21:00\n");
  Type(bench.tui, "u");
  Click(bench, "Rent");
  Type(bench.tui, "!");
  CHECK(bench.Saved() == "- [ ] Rent " + DueIn(0) + " at:21:00!\n");
}

TEST_CASE("tasks: a change made elsewhere is not overwritten") {
  Bench bench("- [ ] Rent " + DueIn(0) + "\n");
  bench.Press(Event::Escape, 2);
  Type(bench.tui, "g");
  std::ofstream(bench.temporary.Path() / "n.md") << "- [ ] Other\n";
  Type(bench.tui, " ");
  CHECK(Disk(bench) == "- [ ] Other\n");
  CHECK(Says(bench, "not there any more"));
}

TEST_CASE("tasks: the note for new ones is a setting") {
  Bench bench("x\n");
  bench.Press(Event::Escape, 2);
  Type(bench.tui, ",");
  bench.Press(Event::ArrowDown, 40).Press(Event::ArrowUp);
  CHECK(Says(bench, "Note for new tasks"));
  bench.Press(Event::Return);
  Name(bench, "house/To do");
  Type(bench.tui, "g");
  Type(bench.tui, "a");
  Type(bench.tui, "Sweep tomorrow");
  bench.Press(Event::Return);
  CHECK(Disk(bench, "house/To do.md")
            .ends_with("- [ ] Sweep " + DueIn(1) + "\n"));
}

}  // namespace mandua::testing
