#pragma once

#include <ftxui/screen/color.hpp>

#include "mandua/settings.h"

namespace mandua {

/** @brief Colours of the current theme in the terminal. */
struct TerminalColours {
  /** @brief Background of the list and the chrome. */
  ftxui::Color sidebar;
  /** @brief Background of notes. */
  ftxui::Color surface;
  /** @brief Background of what floats over the note. */
  ftxui::Color raised;
  /** @brief Lines between areas. */
  ftxui::Color border;
  /** @brief Primary text. */
  ftxui::Color text;
  /** @brief Text over `raised`. */
  ftxui::Color bright;
  /** @brief Secondary text. */
  ftxui::Color muted;
  /** @brief What is active or done. */
  ftxui::Color accent;
  /** @brief What can be followed. */
  ftxui::Color link;
  /** @brief Today, in a task. */
  ftxui::Color date;
  /** @brief A task that is late. */
  ftxui::Color overdue;
  /** @brief Background of where something dragged would go. */
  ftxui::Color selection;
  /** @brief What went wrong. */
  ftxui::Color warning;
  /** @brief Code. */
  ftxui::Color code;
};

/** @brief Gets the current colours.
 * @return Colours chosen by the last ApplyTheme.
 */
const TerminalColours& Colours();

/** @brief Switches the colours.
 * @param settings Preferences holding the theme and accent.
 */
void ApplyTheme(const Settings& settings);

}  // namespace mandua
