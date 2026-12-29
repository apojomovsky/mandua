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
  /** @brief Raised elements such as hovered rows and code. */
  std::uint32_t raised;
  /** @brief Selected row. */
  std::uint32_t row;
  /** @brief Background of menus and dialogs. */
  std::uint32_t popup;
  /** @brief Hairline separators. */
  std::uint32_t border;
  /** @brief Border of fields, buttons and empty checkboxes. */
  std::uint32_t outline;
  /** @brief Scroll bars. */
  std::uint32_t thumb;
  /** @brief Primary text. */
  std::uint32_t text;
  /** @brief Strong text such as headings. */
  std::uint32_t bright;
  /** @brief Secondary text. */
  std::uint32_t muted;
  /** @brief Markers, the caret and what is active or done. */
  std::uint32_t accent;
  /** @brief What can be followed. */
  std::uint32_t link;
  /** @brief Background of selected text. */
  std::uint32_t selection;
  /** @brief Today, in a task. */
  std::uint32_t date;
  /** @brief A task that is late. */
  std::uint32_t overdue;
  /** @brief Warnings such as conflicts and failed saves. */
  std::uint32_t warning;
  /** @brief Things in order, such as a working connection. */
  std::uint32_t good;
  /** @brief Code text. */
  std::uint32_t code;
  /** @brief Words of a language, in code. */
  std::uint32_t code_keyword;
  /** @brief Strings, in code. */
  std::uint32_t code_string;
  /** @brief Numbers and constants, in code. */
  std::uint32_t code_number;
};

/** @brief Accent colours to choose from, the default first. */
inline constexpr std::string_view kAccentNames[] = {"coral", "violet", "blue",
                                                    "green", "orange"};

/** @brief Works out the colours of the chosen theme.
 * @param settings Preferences holding the theme and accent.
 * @return Its colours; an unknown accent becomes the default.
 */
[[nodiscard]] ThemeColours ColoursOf(const Settings& settings);

}  // namespace mandua
