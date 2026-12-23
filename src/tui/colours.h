#pragma once

#include <ftxui/screen/color.hpp>

namespace mandua {

/** @brief Colour of what is active or can be followed. */
inline const auto kAccent = ftxui::Color::RGB(167, 139, 250);
/** @brief Colour of secondary text. */
inline const auto kMuted = ftxui::Color::RGB(130, 130, 145);
/** @brief Colour of code. */
inline const auto kCode = ftxui::Color::RGB(152, 195, 121);
/** @brief Background of what floats over the note. */
inline const auto kRaised = ftxui::Color::RGB(48, 48, 60);
/** @brief Text over `kRaised`. */
inline const auto kBright = ftxui::Color::RGB(235, 235, 242);

}  // namespace mandua
