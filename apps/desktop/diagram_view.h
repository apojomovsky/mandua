#pragma once

#include <wx/bitmap.h>
#include <wx/html/winpars.h>
#include <wx/window.h>

#include <functional>
#include <string>
#include <vector>

#include "mandua/diagram.h"

namespace mandua::gui {

/** @brief Gets what draws the diagrams of all windows.
 * @return Drawer using the fonts installed beside the program, if any.
 */
Diagrams& SharedDiagrams();

/** @brief Starts reading the fonts of the system on another thread.
 *
 * The first diagram with letters that the fonts of the app lack would pay
 * it on this thread; called once, when the app starts.
 */
void WarmDiagrams();

/** @brief Draws a diagram in the current theme, sharp on this screen.
 * @param window Window it is for.
 * @param source Mermaid source.
 * @param size Size of its text, in points at normal zoom.
 * @param width Widest it can be, in pixels, or 0 for any width.
 * @param problem Receives why it could not be drawn.
 * @return Picture, or an invalid one if it could not be drawn.
 */
wxBitmap DrawDiagram(const wxWindow* window, const std::string& source,
                     double size, int width, std::string& problem);

/** @brief Makes what handles `<diagram number="0">` in HTML.
 * @param find Gets the picture with a number, or an invalid one.
 * @return Handler, for the parser to own.
 */
wxHtmlTagHandler* NewDiagramHandler(std::function<wxBitmap(int)> find);

/** @brief Shows the diagrams of a note one at a time, to zoom and move around.
 * @param parent Window it goes over.
 * @param sources Mermaid sources, at least one.
 * @param first Which one to start with.
 */
void ShowDiagrams(wxWindow* parent, std::vector<std::string> sources,
                  std::size_t first);

}  // namespace mandua::gui
