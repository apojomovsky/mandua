#pragma once

#include <wx/font.h>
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

/** @brief Gets the line through struck text, at the middle of its letters.
 * @param font Font of the text, whose size decides where the line goes.
 * @param from Left end.
 * @param to Right end.
 * @param baseline Where the letters stand.
 * @return Area to fill.
 */
[[nodiscard]] wxRect StrikeLine(const wxFont& font, int from, int to,
                                int baseline);

}  // namespace mandua::gui
