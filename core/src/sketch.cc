#include "mandua/sketch.h"

#include <iterator>
#include <utility>

#include "mandua/language.h"

namespace mandua {
namespace {

using Kind = SketchShape::Kind;

// What a computer or a phone has on its screen.
enum class Screen { kEmpty, kNotes, kPage, kNumber };

constexpr const char* kNumber = "4719";
// Where the lines between devices are, as high as the middle of their screens.
constexpr double kMiddle = 56;

class Drawing {
 public:
  void Box(double x, double y, double width, double height, double corner,
           Ink ink, std::optional<Ink> fill = std::nullopt) {
    shapes_.push_back({.kind = Kind::kBox,
                       .ink = ink,
                       .x = x,
                       .y = y,
                       .width = width,
                       .height = height,
                       .radius = corner,
                       .fill = fill});
  }

  void Line(double x, double y, double width, double height, Ink ink) {
    shapes_.push_back({.kind = Kind::kLine,
                       .ink = ink,
                       .x = x,
                       .y = y,
                       .width = width,
                       .height = height});
  }

  void Arc(double x, double y, double radius, double start, double sweep,
           Ink ink) {
    shapes_.push_back({.kind = Kind::kArc,
                       .ink = ink,
                       .x = x,
                       .y = y,
                       .radius = radius,
                       .start = start,
                       .sweep = sweep});
  }

  void Dot(double x, double y, double radius, Ink ink) {
    shapes_.push_back(
        {.kind = Kind::kDot, .ink = ink, .x = x, .y = y, .radius = radius});
  }

  void Text(double x, double y, double size, std::string text) {
    shapes_.push_back({.kind = Kind::kText,
                       .ink = Ink::kText,
                       .x = x,
                       .y = y,
                       .radius = size,
                       .text = std::move(text)});
  }

  // A computer is 104 wide with its base, which begins at `x`.
  void Computer(double x, Ink ink, Screen screen) {
    Box(x + 10, 24, 84, 56, 6, ink, Ink::kInside);
    Box(x, 84, 104, 6, 3, ink, Ink::kInside);
    switch (screen) {
      case Screen::kEmpty:
        break;
      case Screen::kNotes:
        Line(x + 28, 40, 34, 0, ink);
        Line(x + 28, 49, 34, 0, ink);
        Line(x + 28, 58, 22, 0, ink);
        break;
      case Screen::kPage:
        Box(x + 40, 36, 24, 32, 3, ink, Ink::kGround);
        Line(x + 46, 45, 12, 0, ink);
        Line(x + 46, 53, 12, 0, ink);
        break;
      case Screen::kNumber:
        Text(x + 52, 52, 20, kNumber);
        break;
    }
  }

  // A phone is 38 wide, from `x`.
  void Phone(double x, Ink ink, Screen screen) {
    Box(x, 22, 38, 68, 8, ink, Ink::kInside);
    Line(x + 15, 82, 8, 0, ink);
    switch (screen) {
      case Screen::kNotes:
        Line(x + 9, 40, 20, 0, ink);
        Line(x + 9, 49, 20, 0, ink);
        Line(x + 9, 58, 8, 0, ink);
        break;
      case Screen::kNumber:
        Text(x + 19, kMiddle, 12, kNumber);
        break;
      case Screen::kEmpty:
      case Screen::kPage:
        break;
    }
  }

  // What a computer may show in the colour of another device: a code, or a
  // field to type in. `x` is that of the computer.
  void Code(double x, Ink ink) {
    for (const auto& [right, down] : {std::pair{37, 37}, {55, 37}, {37, 55}}) {
      Box(x + right, down, 11, 11, 2, ink);
    }
    for (const auto& [right, down] :
         {std::pair{57, 57}, {64, 57}, {60, 63}, {66, 65}}) {
      Box(x + right, down, 1.6, 1.6, 0, ink, ink);
    }
  }

  void Field(double x, Ink ink) {
    Box(x + 26, 43, 52, 20, 5, ink, Ink::kGround);
  }

  // The camera of a phone at `x`.
  void Camera(double x, Ink ink) { Arc(x + 19, 38, 5, 0, 360, ink); }

  void Arrow(double from, double to) {
    Line(from, kMiddle, to - from, 0, Ink::kAccent);
    Line(to - 6, kMiddle - 6, 6, 6, Ink::kAccent);
    Line(to - 6, kMiddle + 6, 6, -6, Ink::kAccent);
  }

  void Dots(double from, double to, Ink ink) {
    for (int i = 0; from + 8 * i <= to; ++i) {
      Dot(from + 8 * i, kMiddle, 1.6, ink);
    }
  }

  // A tick over the line that joins two devices.
  void Joined(double from, double to) {
    Line(from, kMiddle, to - from, 0, Ink::kGood);
    const double middle = (from + to) / 2;
    Dot(middle, kMiddle, 13, Ink::kGood);
    Line(middle - 5, kMiddle, 4, 4, Ink::kGround);
    Line(middle - 1, kMiddle + 4, 7, -8, Ink::kGround);
  }

  // An exclamation mark over dots that do not arrive.
  void Apart(double from, double to) {
    const double middle = (from + to) / 2;
    for (const double way : {-1, 1}) {
      for (int away = 20; away <= middle - from; away += 8) {
        Dot(middle + way * away, kMiddle, 1.6, Ink::kWarning);
      }
    }
    Dot(middle, kMiddle, 13, Ink::kWarning);
    Line(middle, kMiddle - 6, 0, 7, Ink::kGround);
    Dot(middle, kMiddle + 6, 1.4, Ink::kGround);
  }

  void Lock() {
    Line(153, 49, 0, -5, Ink::kAccent);
    Arc(160, 44, 7, 180, 180, Ink::kAccent);
    Line(167, 44, 0, 5, Ink::kAccent);
    Box(148, 49, 24, 18, 4, Ink::kAccent, Ink::kInside);
  }

  void Sheet() {
    Box(124, 10, 72, 92, 6, Ink::kMuted, Ink::kInside);
    Arc(149, 40, 9, 0, 360, Ink::kAccent);
    Line(158, 40, 24, 0, Ink::kAccent);
    Line(173, 40, 0, 7, Ink::kAccent);
    Line(181, 40, 0, 6, Ink::kAccent);
    Line(138, 66, 44, 0, Ink::kMuted);
    Line(138, 75, 44, 0, Ink::kMuted);
    Line(138, 84, 32, 0, Ink::kMuted);
  }

  // What the camera of a phone sees, in short lines.
  void Sight(double from, double to) {
    for (const double side : {-1, 1}) {
      for (int i = 0; from + 8 * i + 3 <= to; ++i) {
        const double x = from + 8 * i;
        // Closer together as they come to the phone.
        const auto away = [&](double at) {
          return side * (17 - 12 * (at - from) / (to - from));
        };
        Line(x, kMiddle + 1 + away(x), 3, away(x + 3) - away(x), Ink::kAccent);
      }
    }
  }

  void AlwaysOn() {
    Box(158, 40, 60, 34, 7, Ink::kAccent, Ink::kInside);
    Dot(171, 57, 3.5, Ink::kGood);
    Line(184, 57, 20, 0, Ink::kAccent);
    Line(122, 57, 26, 0, Ink::kAccent);
    Line(228, 57, 30, 0, Ink::kAccent);
  }

  void Again() {
    Arc(227.6, 54.6, 20, 227, 285, Ink::kAccent);
    Line(214, 26, 0, 14, Ink::kAccent);
    Line(214, 40, 14, 0, Ink::kAccent);
  }

  std::vector<SketchShape> Take() { return std::move(shapes_); }

 private:
  std::vector<SketchShape> shapes_;
};

struct Told {
  std::string_view name;
  const char* description;
};

// In the order of Sketch.
constexpr Told kTold[] = {
    {"notJoined", Mark("A computer and a phone that are not connected yet")},
    {"locked", Mark("A computer with a lock")},
    {"recoverySheet", Mark("A sheet of paper with a key")},
    {"phoneReadsCode",
     Mark("A phone points its camera at the code on a computer")},
    {"phoneSendsNotes", Mark("Notes go from the phone to the computer")},
    {"numberFromPhone",
     Mark("The number on the phone is typed on the computer")},
    {"numberFromComputer",
     Mark("The number on one computer is typed on the other")},
    {"computerJoined", Mark("A computer and a phone with the same notes")},
    {"phoneJoined", Mark("A phone and a computer with the same notes")},
    {"alwaysOn", Mark("An always-on device between a computer and a phone")},
    {"whichComputer", Mark("Two computers, and only one has the notes")},
    {"codeFromComputer",
     Mark("The code on one computer is typed on the other")},
    {"computerSendsNotes", Mark("Notes go from one computer to the other")},
    {"computerApart", Mark("This computer is not connected to the others")},
    {"phoneApart", Mark("This phone is not connected to the computer")},
    {"beginAgain", Mark("This computer begins again")},
    {"codeFromPhone", Mark("A phone sends a code to a computer")},
    {"computersJoined", Mark("Two computers with the same notes")},
};
static_assert(std::size(kTold) == std::size(kSketches));

const Told& ToldOf(Sketch sketch) {
  return kTold[static_cast<std::size_t>(sketch)];
}

}  // namespace

std::vector<SketchShape> ShapesOf(Sketch sketch) {
  constexpr Ink acts = Ink::kAccent;
  constexpr Ink other = Ink::kMuted;
  Drawing to;
  switch (sketch) {
    case Sketch::kNotJoined:
      to.Computer(50, acts, Screen::kNotes);
      to.Dots(169, 217, other);
      to.Phone(232, other, Screen::kEmpty);
      break;
    case Sketch::kLocked:
      to.Computer(108, other, Screen::kEmpty);
      to.Lock();
      break;
    case Sketch::kRecoverySheet:
      to.Sheet();
      break;
    case Sketch::kPhoneReadsCode:
      to.Computer(38, other, Screen::kEmpty);
      to.Code(38, acts);
      to.Sight(152, 227);
      to.Phone(236, acts, Screen::kEmpty);
      to.Camera(236, acts);
      break;
    case Sketch::kPhoneSendsNotes:
      to.Phone(56, acts, Screen::kNotes);
      to.Arrow(112, 162);
      to.Computer(180, other, Screen::kPage);
      break;
    case Sketch::kNumberFromPhone:
      to.Phone(56, acts, Screen::kNumber);
      to.Arrow(112, 162);
      to.Computer(180, other, Screen::kEmpty);
      to.Field(180, acts);
      break;
    case Sketch::kNumberFromComputer:
      to.Computer(34, acts, Screen::kNumber);
      to.Arrow(148, 172);
      to.Computer(184, other, Screen::kEmpty);
      to.Field(184, acts);
      break;
    case Sketch::kComputerJoined:
      to.Computer(38, other, Screen::kNotes);
      to.Joined(152, 226);
      to.Phone(236, other, Screen::kNotes);
      break;
    case Sketch::kComputersJoined:
      to.Computer(10, other, Screen::kNotes);
      to.Joined(124, 196);
      to.Computer(206, other, Screen::kNotes);
      break;
    case Sketch::kPhoneJoined:
      to.Phone(46, other, Screen::kNotes);
      to.Joined(94, 168);
      to.Computer(180, other, Screen::kNotes);
      break;
    case Sketch::kAlwaysOn:
      to.Computer(14, other, Screen::kNotes);
      to.AlwaysOn();
      to.Phone(268, other, Screen::kNotes);
      break;
    case Sketch::kWhichComputer:
      to.Computer(34, acts, Screen::kNotes);
      to.Computer(184, other, Screen::kEmpty);
      to.Text(236, 52, 24, "?");
      break;
    case Sketch::kCodeFromComputer:
      to.Computer(34, acts, Screen::kEmpty);
      to.Code(34, acts);
      to.Arrow(148, 172);
      to.Computer(184, other, Screen::kEmpty);
      to.Field(184, other);
      break;
    case Sketch::kComputerSendsNotes:
      to.Computer(34, acts, Screen::kNotes);
      to.Arrow(148, 172);
      to.Computer(184, other, Screen::kPage);
      break;
    case Sketch::kComputerApart:
      to.Computer(38, acts, Screen::kNotes);
      to.Apart(152, 226);
      to.Phone(236, other, Screen::kEmpty);
      break;
    case Sketch::kPhoneApart:
      to.Phone(46, acts, Screen::kNotes);
      to.Apart(94, 168);
      to.Computer(180, other, Screen::kEmpty);
      break;
    case Sketch::kBeginAgain:
      to.Computer(70, acts, Screen::kNotes);
      to.Again();
      break;
    case Sketch::kCodeFromPhone:
      to.Phone(56, acts, Screen::kEmpty);
      to.Box(63, 48, 24, 12, 3, acts, Ink::kGround);
      to.Arrow(112, 162);
      to.Computer(180, other, Screen::kEmpty);
      to.Field(180, other);
      break;
  }
  return to.Take();
}

std::string_view NameOf(Sketch sketch) {
  return ToldOf(sketch).name;
}

std::string_view DescriptionOf(Sketch sketch) {
  return ToldOf(sketch).description;
}

}  // namespace mandua
