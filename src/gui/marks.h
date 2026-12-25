#pragma once

#include <wx/gdicmn.h>
#include <wx/graphics.h>
#include <wx/window.h>

namespace mandua::gui {

/** @brief Draws the dot of a list item.
 * @param gc Where to draw.
 * @param window Window it is for.
 * @param box Room for the mark, as high as the row.
 */
void DrawBullet(wxGraphicsContext& gc, const wxWindow* window,
                const wxRect& box);

/** @brief Draws the box of a task.
 * @param gc Where to draw.
 * @param window Window it is for.
 * @param box Room for the mark, as high as the row.
 * @param done Whether it is ticked.
 */
void DrawTask(wxGraphicsContext& gc, const wxWindow* window, const wxRect& box,
              bool done);

/** @brief Draws a horizontal rule.
 * @param gc Where to draw.
 * @param window Window it is for.
 * @param box Room for the rule, as high as the row.
 */
void DrawRule(wxGraphicsContext& gc, const wxWindow* window, const wxRect& box);

}  // namespace mandua::gui
