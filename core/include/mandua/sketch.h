#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mandua {

/** @brief The drawings of connecting devices.
 *
 * All are made of four pieces: a computer, a phone, a small box, which is the
 * always-on device, and a sheet of paper.
 */
enum class Sketch {
  /** @brief A computer with notes, dots, and a phone. */
  kNotJoined,
  /** @brief A computer with a lock. */
  kLocked,
  /** @brief A sheet of paper with a key. */
  kRecoverySheet,
  /** @brief A phone that looks at the code of a computer. */
  kPhoneReadsCode,
  /** @brief Notes that go from a phone to a computer. */
  kPhoneSendsNotes,
  /** @brief A number of a phone, to type on a computer. */
  kNumberFromPhone,
  /** @brief A number of a computer, to type on another. */
  kNumberFromComputer,
  /** @brief A computer that is connected to a phone. */
  kComputerJoined,
  /** @brief A phone that is connected to a computer. */
  kPhoneJoined,
  /** @brief An always-on device between a computer and a phone. */
  kAlwaysOn,
  /** @brief Two computers, to say which one has the notes. */
  kWhichComputer,
  /** @brief A code of a computer, to type on another. */
  kCodeFromComputer,
  /** @brief Notes that go from a computer to another. */
  kComputerSendsNotes,
  /** @brief A computer that has to connect again. */
  kComputerApart,
  /** @brief A phone that has to connect again. */
  kPhoneApart,
  /** @brief A computer that begins again. */
  kBeginAgain,
  /** @brief A code that goes from a phone to a computer. */
  kCodeFromPhone,
  /** @brief Two computers that are connected. */
  kComputersJoined,
};

/** @brief All drawings, in order. */
inline constexpr Sketch kSketches[] = {
    Sketch::kNotJoined,          Sketch::kLocked,
    Sketch::kRecoverySheet,      Sketch::kPhoneReadsCode,
    Sketch::kPhoneSendsNotes,    Sketch::kNumberFromPhone,
    Sketch::kNumberFromComputer, Sketch::kComputerJoined,
    Sketch::kPhoneJoined,        Sketch::kAlwaysOn,
    Sketch::kWhichComputer,      Sketch::kCodeFromComputer,
    Sketch::kComputerSendsNotes, Sketch::kComputerApart,
    Sketch::kPhoneApart,         Sketch::kBeginAgain,
    Sketch::kCodeFromPhone,      Sketch::kComputersJoined};

/** @brief Width of every drawing, in its own units. */
inline constexpr int kSketchWidth = 320;
/** @brief Height of every drawing. */
inline constexpr int kSketchHeight = 110;
/** @brief How thick its lines are. Their ends and corners are round. */
inline constexpr int kSketchStroke = 2;

/** @brief What a colour is for; each app knows which one it is now. */
enum class Ink {
  /** @brief Outline of a device that only takes part. */
  kMuted,
  /** @brief The device that one has to act on, and what it does. */
  kAccent,
  /** @brief A connection that works. */
  kGood,
  /** @brief A problem. */
  kWarning,
  /** @brief Numbers and letters. */
  kText,
  /** @brief Inside of a device, a bit apart from what is around. */
  kInside,
  /** @brief What is behind the drawing. */
  kGround,
};

/** @brief One thing to paint, over those before it. */
struct SketchShape {
  /** @brief What it can be. */
  enum class Kind {
    /** @brief Outline of a rectangle with round corners. */
    kBox,
    /** @brief A line. */
    kLine,
    /** @brief Part of the outline of a circle. */
    kArc,
    /** @brief A full circle, without an outline. */
    kDot,
    /** @brief A short text, in bold. */
    kText,
  };
  /** @brief What it is. */
  Kind kind;
  /** @brief Its colour. */
  Ink ink;
  /** @brief Left of a box, beginning of a line, or centre of the rest. */
  double x = 0;
  /** @brief The same, from the top. */
  double y = 0;
  /** @brief Width of a box, or how far to the right a line ends. */
  double width = 0;
  /** @brief Height of a box, or how far down a line ends. */
  double height = 0;
  /** @brief That of corners, arcs and dots; for a text, the size of its
   * letters. */
  double radius = 0;
  /** @brief Where an arc begins: degrees from the right, clockwise. */
  double start = 0;
  /** @brief How many degrees it goes on, clockwise. */
  double sweep = 0;
  /** @brief What a box is filled with, if it is. */
  std::optional<Ink> fill = std::nullopt;
  /** @brief What a text says; the same in every language. */
  std::string text = {};
};

/** @brief Gets what a drawing is made of.
 * @param sketch Drawing.
 * @return Its shapes, in the order to paint them.
 */
[[nodiscard]] std::vector<SketchShape> ShapesOf(Sketch sketch);

/** @brief Gets the name of a drawing, for code in other languages.
 * @param sketch Drawing.
 * @return Name such as `notJoined`.
 */
[[nodiscard]] std::string_view NameOf(Sketch sketch);

/** @brief Says what a drawing shows, to who hears the screen.
 * @param sketch Drawing.
 * @return Text in English, to translate where it is given.
 */
[[nodiscard]] std::string_view DescriptionOf(Sketch sketch);

}  // namespace mandua
