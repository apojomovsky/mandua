#pragma once

#include <functional>

namespace mandua::gui {

/** @brief Tells whether the system is set to light.
 *
 * It is quick, as it is asked for before the first window.
 * @return False if it is dark, or does not say.
 */
[[nodiscard]] bool SystemIsLight();

/** @brief Asks to be told when that may have changed.
 *
 * Windows does not tell: ask it again from time to time.
 * @param changed Called on the thread of the interface, until the app ends.
 */
void OnSystemLook(std::function<void()> changed);

}  // namespace mandua::gui
