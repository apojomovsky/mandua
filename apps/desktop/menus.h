#pragma once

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

}  // namespace mandua::gui
