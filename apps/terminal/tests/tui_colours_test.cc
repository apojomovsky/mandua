// What the terminal app looks like with 16 colours, and with none.
#include <cstdlib>
#include <string>

#include <ftxui/screen/terminal.hpp>

#include "mandua/dates.h"

#include "bench.h"

using namespace mandua;           // NOLINT(google-build-using-namespace)
using namespace mandua::testing;  // NOLINT(google-build-using-namespace)

namespace {

// Uses other colours until the end of a test.
class With {
 public:
  explicit With(Palette palette) { UsePalette(palette); }
  ~With() {
    UsePalette(Palette::kTheme);
    ftxui::Terminal::SetColorSupport(support_);
    ApplyTheme({});
  }
  With(const With&) = delete;
  With& operator=(const With&) = delete;

 private:
  ftxui::Terminal::Color support_ = ftxui::Terminal::ColorSupport();
};

ftxui::Pixel Drawn(const Bench& bench, const std::string& text) {
  const auto at = Where(bench, text);
  return bench.Frame().PixelAt(at.x, at.y);
}

std::string Late() {
  return "Text\n- [ ] Rent due:" + WriteDay(AddDays(Now().day, -3)) + "\n";
}

bool Coloured(const std::string& frame) {
  // Any code that sets a colour: 30 to 49 and 90 to 107.
  for (std::size_t at = frame.find("\x1b["); at != std::string::npos;
       at = frame.find("\x1b[", at + 1)) {
    const auto end = frame.find_first_not_of("0123456789;", at + 2);
    if (end == std::string::npos || frame[end] != 'm') continue;
    std::string codes = frame.substr(at + 2, end - at - 2) + ";";
    for (std::size_t next = codes.find(';'); next != std::string::npos;
         codes.erase(0, next + 1), next = codes.find(';')) {
      const int code = std::atoi(codes.substr(0, next).c_str());
      if ((code >= 30 && code <= 49) || (code >= 90 && code <= 107)) {
        return true;
      }
    }
  }
  return false;
}

}  // namespace

TEST_CASE("colours: with 16 of them, everything can be told apart") {
  const With named(Palette::kNamed);
  Bench bench(Late());
  // The lines between areas, over whatever ground the terminal has.
  const auto border = bench.Frame().PixelAt(31, 8);
  CHECK(border.foreground_color == ftxui::Color(ftxui::Color::GrayDark));
  CHECK(border.background_color == ftxui::Color(ftxui::Color::Default));
  // The note that is open, while the keys are in it.
  CHECK(Drawn(bench, "n ").underlined);
  CHECK(Drawn(bench, "Overdue").foreground_color ==
        ftxui::Color(ftxui::Color::Red));

  Command(bench, "Tasks");
  CHECK(Drawn(bench, "Rent").inverted);
  CHECK(Drawn(bench, "Tasks").inverted);
}

TEST_CASE("colours: with none, words and shapes tell the same") {
  const With none(Palette::kNone);
  Bench bench(Late());
  CHECK(Drawn(bench, "n ").underlined);
  CHECK_FALSE(Coloured(bench.Frame().ToString()));

  Command(bench, "Home");
  CHECK(Says(bench, "Overdue "));
  CHECK_FALSE(Coloured(bench.Frame().ToString()));

  Command(bench, "Tasks");
  CHECK(Drawn(bench, "Rent").inverted);
  CHECK(Drawn(bench, "Tasks").inverted);
  CHECK_FALSE(Coloured(bench.Frame().ToString()));

  // The heart has a colour of its own.
  Command(bench, "About");
  CHECK_FALSE(Coloured(bench.Frame().ToString()));
}

TEST_CASE("colours: NO_COLOR is followed unless it is empty") {
  const With theme(Palette::kTheme);
  ftxui::Terminal::SetColorSupport(ftxui::Terminal::TrueColor);
  setenv("NO_COLOR", "", /*overwrite=*/1);
  CHECK(FindPalette() == Palette::kTheme);
  setenv("NO_COLOR", "1", /*overwrite=*/1);
  CHECK(FindPalette() == Palette::kNone);
  unsetenv("NO_COLOR");
  ftxui::Terminal::SetColorSupport(ftxui::Terminal::Palette16);
  CHECK(FindPalette() == Palette::kNamed);
}
