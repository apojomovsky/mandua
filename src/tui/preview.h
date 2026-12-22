#pragma once

#include <vector>

#include <ftxui/dom/elements.hpp>

#include "mandua/markdown.h"

namespace mandua {

/** @brief Lays out a formatted note for the terminal.
 * @param blocks Parsed note.
 * @return Element that wraps to the width it is given.
 */
[[nodiscard]] ftxui::Element RenderMarkdown(
    const std::vector<markdown::Block>& blocks);

}  // namespace mandua
