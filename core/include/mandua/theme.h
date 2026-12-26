#pragma once

#include <cstdint>
#include <string_view>

#include "mandua/settings.h"

namespace mandua {

/** @brief Colours of a theme, as `0xRRGGBB`, shared by the interfaces. */
struct ThemeColours {
  /** @brief Sidebar and chrome background. */
  std::uint32_t sidebar;
  /** @brief Writing surface background. */
  std::uint32_t surface;
  /** @brief Raised elements such as hovered rows. */
  std::uint32_t raised;
  /** @brief Hairline separators. */
  std::uint32_t border;
  /** @brief Primary text. */
  std::uint32_t text;
  /** @brief Strong text such as headings. */
  std::uint32_t bright;
  /** @brief Secondary text. */
  std::uint32_t muted;
  /** @brief Links, markers and what is active. */
  std::uint32_t accent;
  /** @brief Selected row and text selection background. */
  std::uint32_t selection;
  /** @brief Warnings such as conflicts and failed saves. */
  std::uint32_t warning;
  /** @brief Things in order, such as a working connection. */
  std::uint32_t good;
  /** @brief Code text. */
  std::uint32_t code;
};

/** @brief Accent colours to choose from, the default first. */
inline constexpr std::string_view kAccentNames[] = {"violet", "blue", "green",
                                                    "orange"};

/** @brief Works out the colours of the chosen theme.
 * @param settings Preferences holding the theme and accent.
 * @return Its colours; an unknown accent becomes the default.
 */
[[nodiscard]] ThemeColours ColoursOf(const Settings& settings);

}  // namespace mandua
