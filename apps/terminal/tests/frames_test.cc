// What is sent to the terminal: only what changed, with the same result.
#include "terminal/frames.h"

#include <random>
#include <sstream>
#include <string>
#include <vector>

#include <ftxui/screen/string.hpp>

#include "bench.h"

using namespace mandua;           // NOLINT(google-build-using-namespace)
using namespace mandua::testing;  // NOLINT(google-build-using-namespace)

namespace {

constexpr int kWidth = 24;
constexpr int kHeight = 6;

// A terminal, with what these codes need. Its styles are the codes since the
// last plain one, sorted out by drawing the same thing whole.
class Terminal {
 public:
  Terminal(int width, int height)
      : cells_(static_cast<std::size_t>(height),
               std::vector<std::string>(static_cast<std::size_t>(width), " ")) {
  }

  void Show(const std::string& sent) {
    for (std::size_t at = 0; at < sent.size();) {
      if (sent[at] == '\0') {
        ++at;
      } else if (sent.compare(at, 2, "\x1b]") == 0) {
        at = sent.find("\x1b\\", at) + 2;
      } else if (sent[at] == '\x1b') {
        const auto end = sent.find_first_of(
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", at);
        Code(sent.substr(at + 2, end - at - 2), sent[end]);
        at = end + 1;
      } else {
        const auto end = std::min(sent.find('\x1b', at), sent.size());
        for (const auto& glyph :
             ftxui::Utf8ToGlyphs(sent.substr(at, end - at))) {
          REQUIRE(x < cells_[y].size());
          cells_[y][x++] = glyph + "|" + style_;
        }
        at = end;
      }
    }
  }

  [[nodiscard]] const auto& Cells() const { return cells_; }

  std::size_t x = 0;
  std::size_t y = 0;
  bool shown = true;

 private:
  void Code(std::string value, char letter) {
    if (letter == 'm') {
      style_ = value.starts_with("0;") ? value.substr(2) : value;
    } else if (letter == 'H') {
      const auto gap = value.find(';');
      y = std::stoul(value.substr(0, gap)) - 1;
      x = std::stoul(value.substr(gap + 1)) - 1;
    } else if (letter == 'J') {
      for (auto& row : cells_) std::fill(row.begin(), row.end(), " ");
    } else if (value == "?25") {
      shown = letter == 'h';
    }
  }

  std::vector<std::vector<std::string>> cells_;
  std::string style_;
};

// What FTXUI writes for a frame, with its cursor at a place.
std::string Written(const ftxui::Screen& screen, int x, int y) {
  std::string text = screen.ResetPosition() + screen.ToString();
  const int up = screen.dimy() - 1 - y;
  const int left = screen.dimx() - 1 - x;
  if (up > 0) text += "\x1b[" + std::to_string(up) + "A";
  if (left > 0) text += "\x1b[" + std::to_string(left) + "D";
  return text + "\x1b[?25h\x1b[5 q" + std::string(1, '\0');
}

ftxui::Screen Wide(const Bench& bench) {
  auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(200),
                                      ftxui::Dimension::Fixed(50));
  ftxui::Render(screen, bench.tui->Render());
  return screen;
}

}  // namespace

TEST_CASE("frames: a letter takes little, and the same frame nothing") {
  Bench bench("# Title\n\nSome text here\n\nmore\n");
  Frames frames;
  Wide(bench);
  const auto first = Written(Wide(bench), 40, 6);
  CHECK(frames.Next(first).size() > 1000);
  // The clock draws, and nothing is another.
  CHECK(frames.Next(first).empty());
  Type(bench.tui, "x");
  const auto sent = frames.Next(Written(Wide(bench), 41, 6));
  CHECK_FALSE(sent.empty());
  CHECK(sent.size() < 200);
}

TEST_CASE("frames: only moving the cursor sends only that") {
  Frames frames;
  const auto screen = ftxui::Screen(10, 4);
  (void)frames.Next(Written(screen, 1, 1));
  CHECK(frames.Next(Written(screen, 3, 2)) == "\x1b[3;4H");
}

TEST_CASE("frames: the changes leave what drawing it all does") {
  const std::vector<std::string> glyphs = {
      "a", "b", " ",      "\u2502",  "\u00f1",
      "",  "~", "\u4f60", "e\u0301", "\U0001f600"};
  std::mt19937 random(7);  // NOLINT: the same ones each time
  const auto any = [&random](int most) {
    return static_cast<int>(random() % static_cast<unsigned>(most));
  };
  Frames frames;
  Terminal terminal(kWidth, kHeight);
  auto screen = ftxui::Screen(kWidth, kHeight);
  for (int step = 0; step < 400; ++step) {
    for (int i = any(12); i > 0; --i) {
      const int x = any(kWidth);
      auto& pixel = screen.PixelAt(x, any(kHeight));
      const auto& glyph = glyphs[static_cast<std::size_t>(any(10))];
      // The last column has no room for a wide one.
      pixel.character =
          x == kWidth - 1 && ftxui::string_width(glyph) == 2 ? "w" : glyph;
      pixel.bold = any(3) == 0;
      pixel.dim = any(4) == 0;
      pixel.inverted = any(4) == 0;
      pixel.underlined = any(4) == 0;
      pixel.foreground_color = any(2) == 0 ? ftxui::Color(ftxui::Color::Red)
                                           : ftxui::Color::RGB(1, 2, 3);
      pixel.background_color = any(3) == 0
                                   ? ftxui::Color(ftxui::Color::GrayDark)
                                   : ftxui::Color(ftxui::Color::Default);
    }
    // As the app does, nothing is under the second half of a wide one.
    for (int y = 0; y < kHeight; ++y) {
      for (int x = 0; x + 1 < kWidth; ++x) {
        if (ftxui::string_width(screen.PixelAt(x, y).character) != 2) continue;
        screen.PixelAt(++x, y).character = "";
      }
    }
    const int x = any(kWidth);
    const int y = any(kHeight);
    const auto written = Written(screen, x, y);
    terminal.Show(frames.Next(written));

    Frames whole;
    Terminal other(kWidth, kHeight);
    other.Show(whole.Next(written));
    REQUIRE(terminal.Cells() == other.Cells());
    REQUIRE(terminal.x == static_cast<std::size_t>(x));
    REQUIRE(terminal.y == static_cast<std::size_t>(y));
    REQUIRE(terminal.shown);
  }
}

TEST_CASE("frames: another size, or another screen, is drawn whole") {
  Frames frames;
  const auto small = Written(ftxui::Screen(10, 4), 1, 1);
  const auto whole = frames.Next(small);
  CHECK(frames.Next(small).empty());
  // With another number of rows, and then of columns.
  CHECK(frames.Next(Written(ftxui::Screen(10, 5), 1, 1)).size() > whole.size());
  CHECK(frames.Next(Written(ftxui::Screen(12, 5), 1, 1)).size() > whole.size());
  (void)frames.Next(small);
  frames.Forget();
  CHECK(frames.Next(small) == whole);
  // The mouse and what is copied change nothing on the screen.
  for (const std::string same :
       {"\x1b[?1002h\x1b[?1006h", "\x1b]52;c;YQ==\a"}) {
    CHECK(frames.Next(same) == same);
    CHECK(frames.Next(small).empty());
  }
  const std::string leaves = "\x1b[?1049h";
  CHECK(frames.Next(leaves) == leaves);
  CHECK(frames.Next(small) == whole);
}

TEST_CASE("frames: a stream sends the changes, and is given back") {
  std::ostringstream out;
  const auto screen = Written(ftxui::Screen(10, 4), 1, 1);
  {
    FrameStream frames(out);
    out << screen << std::flush;
    const auto size = out.view().size();
    out << screen << std::flush;
    CHECK(size > 0);
    CHECK(out.view().size() == size);
  }
  out << "end";
  CHECK(out.str().ends_with("end"));
}
