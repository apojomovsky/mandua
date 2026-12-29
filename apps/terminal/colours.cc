#include "terminal/colours.h"

#include <cstdint>

#include "mandua/theme.h"

namespace mandua {
namespace {

ftxui::Color Rgb(std::uint32_t value) {
  return ftxui::Color::RGB(static_cast<std::uint8_t>(value >> 16),
                           static_cast<std::uint8_t>(value >> 8),
                           static_cast<std::uint8_t>(value));
}

TerminalColours Convert(const Settings& settings) {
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

}  // namespace mandua
