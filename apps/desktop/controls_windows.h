#pragma once

#include <wx/window.h>

namespace mandua::gui {

/** @brief Name of a button that stands out without being the usual one. */
inline constexpr const char* kMainButton = "main";

/** @brief Draws a field or a button in our colours, or chooses scroll bars that
 * go with them.
 * @param window Any window of the app.
 */
void DressControl(wxWindow* window);

}  // namespace mandua::gui
