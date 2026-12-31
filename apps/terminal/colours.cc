#include "terminal/colours.h"

#include <cstdint>
#include <cstdlib>
#include <string>

#include <ftxui/screen/terminal.hpp>

#include "mandua/theme.h"

namespace mandua {
namespace {

ftxui::Color Rgb(std::uint32_t value) {
  return ftxui::Color::RGB(static_cast<std::uint8_t>(value >> 16),
                           static_cast<std::uint8_t>(value >> 8),
                           static_cast<std::uint8_t>(value));
}

Palette& InUse() {
  static Palette palette = Palette::kTheme;
  return palette;
}

// Red is for what is late or wrong, so an accent like it is another one. Blue
// is hard to read on black.
ftxui::Color NamedAccent(const std::string& accent) {
  if (accent == "green") return ftxui::Color::Green;
  if (accent == "blue") return ftxui::Color::Cyan;
  if (accent == "orange") return ftxui::Color::Yellow;
  return ftxui::Color::Magenta;
}

// The background is unknown, and so is whether other colours can be read on it.
TerminalColours Named(const Settings& settings) {
  TerminalColours colours;
  colours.border = ftxui::Color::GrayDark;
  colours.accent = NamedAccent(settings.accent);
  colours.link = ftxui::Color::Cyan;
  colours.date = ftxui::Color::Green;
  colours.overdue = ftxui::Color::Red;
  colours.warning = ftxui::Color::Red;
  colours.code_keyword = ftxui::Color::Magenta;
  colours.code_string = ftxui::Color::Green;
  colours.code_number = ftxui::Color::Cyan;
  return colours;
}

TerminalColours Convert(const Settings& settings) {
  if (InUse() == Palette::kNone) return {};
  if (InUse() == Palette::kNamed) return Named(settings);
  const auto from = ColoursOf(settings);
  return {Rgb(from.sidebar),     Rgb(from.surface),    Rgb(from.raised),
          Rgb(from.border),      Rgb(from.text),       Rgb(from.bright),
          Rgb(from.muted),       Rgb(from.accent),     Rgb(from.link),
          Rgb(from.date),        Rgb(from.overdue),    Rgb(from.selection),
          Rgb(from.warning),     Rgb(from.code),       Rgb(from.code_keyword),
          Rgb(from.code_string), Rgb(from.code_number)};
}

TerminalColours& Current() {
  static TerminalColours colours = Convert({});
  return colours;
}

}  // namespace

ftxui::Color TerminalColours::Of(markdown::Ink ink) const {
  switch (ink) {
    case markdown::Ink::kKeyword:
      return code_keyword;
    case markdown::Ink::kString:
      return code_string;
    case markdown::Ink::kNumber:
      return code_number;
    case markdown::Ink::kComment:
      return muted;
    case markdown::Ink::kPlain:
      break;
  }
  return code;
}

const TerminalColours& Colours() {
  return Current();
}

void ApplyTheme(const Settings& settings) {
  Current() = Convert(settings);
}

Palette FindPalette() {
  const char* none = std::getenv("NO_COLOR");
  if (none != nullptr && *none != '\0') return Palette::kNone;
  return ftxui::Terminal::ColorSupport() <= ftxui::Terminal::Palette16
             ? Palette::kNamed
             : Palette::kTheme;
}

void UsePalette(Palette palette) {
  InUse() = palette;
}

Palette UsedPalette() {
  return InUse();
}

ftxui::Decorator Highlighted() {
  if (InUse() != Palette::kTheme) return ftxui::inverted;
  return ftxui::bgcolor(Colours().raised);
}

ftxui::Decorator Underlaid() {
  if (InUse() != Palette::kTheme) return ftxui::underlined;
  return ftxui::bgcolor(Colours().raised);
}

}  // namespace mandua
