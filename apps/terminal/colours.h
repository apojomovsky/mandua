#pragma once

#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/color.hpp>

#include "mandua/code.h"
#include "mandua/settings.h"

namespace mandua {

/** @brief Which colours the terminal can show, or the user wants. */
enum class Palette {
  /** @brief Those of the theme. */
  kTheme,
  /** @brief The 16 that every terminal names, over its own background. */
  kNamed,
  /** @brief None: only bold, underlined, struck and inverted text. */
  kNone,
};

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
  /** @brief Words of a language, in code. */
  ftxui::Color code_keyword;
  /** @brief Strings, in code. */
  ftxui::Color code_string;
  /** @brief Numbers and constants, in code. */
  ftxui::Color code_number;

  /** @brief Gets the colour of a piece of a program.
   * @param ink What the piece is.
   * @return Its colour.
   */
  [[nodiscard]] ftxui::Color Of(markdown::Ink ink) const;
};

/** @brief Gets the current colours.
 * @return Colours chosen by the last ApplyTheme.
 */
const TerminalColours& Colours();

/** @brief Switches the colours.
 * @param settings Preferences holding the theme and accent.
 */
void ApplyTheme(const Settings& settings);

/** @brief Asks the terminal which colours it shows, and `NO_COLOR` whether
 * the user wants none.
 * @return The palette to use.
 */
[[nodiscard]] Palette FindPalette();

/** @brief Uses other colours, from the next ApplyTheme.
 * @param palette Which ones.
 */
void UsePalette(Palette palette);

/** @brief Gets the palette in use.
 * @return What the last UsePalette said, or that of the theme.
 */
[[nodiscard]] Palette UsedPalette();

/** @brief Marks the row that the keys act on.
 * @return Another background, or inverted text without one.
 */
[[nodiscard]] ftxui::Decorator Highlighted();

/** @brief Marks a field, or what is current while the keys are elsewhere.
 * @return Another background, or underlined text without one.
 */
[[nodiscard]] ftxui::Decorator Underlaid();

}  // namespace mandua
