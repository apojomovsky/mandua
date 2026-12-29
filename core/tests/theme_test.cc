#include "mandua/theme.h"

#include <cmath>
#include <iterator>
#include <string>

#include <catch2/catch_test_macros.hpp>

namespace {

double Channel(std::uint32_t value) {
  const double part = (value & 0xffU) / 255.0;
  return part <= 0.04045 ? part / 12.92 : std::pow((part + 0.055) / 1.055, 2.4);
}

double Light(std::uint32_t colour) {
  return 0.2126 * Channel(colour >> 16U) + 0.7152 * Channel(colour >> 8U) +
         0.0722 * Channel(colour);
}

// As the Web Content Accessibility Guidelines measure it.
double Contrast(std::uint32_t one, std::uint32_t other) {
  const double a = Light(one) + 0.05;
  const double b = Light(other) + 0.05;
  return a > b ? a / b : b / a;
}

}  // namespace

TEST_CASE("text is readable on everything behind it") {
  REQUIRE(std::abs(Contrast(0x000000, 0xffffff) - 21) < 0.01);
  for (const bool light : {false, true}) {
    for (const auto accent : mandua::kAccentNames) {
      mandua::Settings settings;
      settings.light_theme = light;
      settings.accent = accent;
      const auto theme = mandua::ColoursOf(settings);
      for (const auto text :
           {theme.text, theme.bright, theme.muted, theme.accent, theme.link,
            theme.date, theme.overdue, theme.warning, theme.good, theme.code,
            theme.code_keyword, theme.code_string, theme.code_number}) {
        for (const auto behind : {theme.sidebar, theme.surface, theme.raised,
                                  theme.row, theme.popup}) {
          INFO(accent << (light ? " light " : " dark ") << std::hex << text
                      << " on " << behind);
          CHECK(Contrast(text, behind) >= 4.5);
        }
      }
      CHECK(Contrast(theme.text, theme.selection) >= 4.5);
      CHECK(Contrast(theme.bright, theme.selection) >= 4.5);
      // What is written on a filled button or in a ticked box.
      CHECK(Contrast(theme.surface, theme.accent) >= 4.5);
    }
  }
}

TEST_CASE(
    "an unknown accent is the first one, and only that has its own links") {
  mandua::Settings settings;
  CHECK(settings.accent == mandua::kAccentNames[0]);
  const auto first = mandua::ColoursOf(settings);
  CHECK(first.link != first.accent);
  settings.accent = "plaid";
  CHECK(mandua::ColoursOf(settings).accent == first.accent);
  for (std::size_t i = 1; i < std::size(mandua::kAccentNames); ++i) {
    settings.accent = mandua::kAccentNames[i];
    const auto theme = mandua::ColoursOf(settings);
    CHECK(theme.link == theme.accent);
    CHECK(theme.accent != first.accent);
  }
}
