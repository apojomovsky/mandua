#pragma once

#include <wx/menu.h>

namespace mandua::gui {

/** @brief Corrects how GTK opens and closes menus, for those made later.
 *
 * It places a menu with the size that it had the last time. After the letters
 * grow, it would open too small for its items, with arrows instead of them.
 * It also ignores a click on an open menu of a bar in the half second after it
 * opened, which now closes it.
 * And a menu stays open over the windows of other apps, if the desktop keeps
 * keys such as Alt+Tab for itself. Now it closes when another app is chosen.
 */
void ImproveMenus();

#ifdef __WXMSW__
/** @brief Gives a menu our colours, which Windows does not do by itself.
 * @param menu Menu that is about to be shown.
 */
void DressMenu(const wxMenu* menu);

/** @brief Asks Windows for dark or light edges of menus and the like.
 *
 * Does nothing before Windows 10 of 2019.
 * @param dark Whether the theme is dark.
 */
void DarkenSystem(bool dark);
#endif

}  // namespace mandua::gui
