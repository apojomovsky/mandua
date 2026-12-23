#pragma once

#include <deque>
#include <string>
#include <vector>

#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/box.hpp>

#include "mandua/markdown.h"

namespace mandua {

/** @brief What can be clicked in a formatted note, filled in by drawing it. */
struct PreviewTargets {
  /** @brief A piece of a link to a note. */
  struct Link {
    /** @brief Where it is on the screen. */
    ftxui::Box box;
    /** @brief What it links to. */
    std::string target;
  };
  // Drawing keeps references, which these containers do not move.
  /** @brief Checkboxes, in the order of the note. */
  std::deque<ftxui::Box> tasks;
  /** @brief Links to notes. */
  std::deque<Link> links;
};

/** @brief Lays out a formatted note for the terminal.
 * @param blocks Parsed note.
 * @param targets Receives what can be clicked; must outlive the element.
 * @return Element that wraps to the width it is given.
 */
[[nodiscard]] ftxui::Element RenderMarkdown(
    const std::vector<markdown::Block>& blocks, PreviewTargets& targets);

}  // namespace mandua
