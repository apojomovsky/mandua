#pragma once

#include <deque>
#include <string>
#include <string_view>
#include <vector>

#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/box.hpp>

#include "mandua/diagram.h"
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
  /** @brief A diagram that was drawn. */
  struct Figure {
    /** @brief Where it is on the screen. */
    ftxui::Box box;
    /** @brief Which one of the note it is, from 0. */
    std::size_t index = 0;
  };
  // Drawing keeps references, which these containers do not move.
  /** @brief Checkboxes, in the order of the note. */
  std::deque<ftxui::Box> tasks;
  /** @brief Links to notes. */
  std::deque<Link> links;
  /** @brief Diagrams, in the order of the note. */
  std::deque<Figure> diagrams;
};

/** @brief Makes text safe to show, as a terminal acts on control characters.
 * @param text Text of a note.
 * @return The same with blanks instead of those.
 */
[[nodiscard]] std::string PrintableLine(const std::string& text);

/** @brief Tells the lines of a diagram from its text.
 * @param character One character.
 * @return Whether it draws a line, a block or an arrow.
 */
[[nodiscard]] bool IsDiagramLine(std::string_view character);

/** @brief Lays out a formatted note for the terminal.
 * @param blocks Parsed note.
 * @param targets Receives what can be clicked; must outlive the element.
 * @param diagrams Draws the diagrams.
 * @param columns Width of the place it goes in, for diagrams to fit.
 * @return Element that wraps to the width it is given.
 */
[[nodiscard]] ftxui::Element RenderMarkdown(
    const std::vector<markdown::Block>& blocks, PreviewTargets& targets,
    Diagrams& diagrams, int columns);

/** @brief Lays out lines of a diagram, telling its lines from its text.
 * @param drawing Lines given by Diagrams::Text().
 * @param x Columns to skip.
 * @param y Lines to skip.
 * @return Element that is cut where its place ends.
 */
[[nodiscard]] ftxui::Element DiagramLines(const std::string& drawing, int x = 0,
                                          int y = 0);

}  // namespace mandua
