#pragma once

namespace mandua::gui {

/** @brief Tells whether the app can start with the session.
 * @return False if it is not installed on this computer, as in a container.
 */
[[nodiscard]] bool CanStartAtLogin();

/** @brief Tells whether the app starts with the session.
 * @return False also if the system has it turned off.
 */
[[nodiscard]] bool StartsAtLogin();

/** @brief Has the app start with the session, with only its icon, or not.
 * @param on Whether it does.
 * @throws std::runtime_error if the system does not let it.
 */
void StartAtLogin(bool on);

}  // namespace mandua::gui
