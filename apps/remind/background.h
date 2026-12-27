#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace mandua::remind {

/** @brief Finds how to start the program that reminds with no app open.
 * @return Program and arguments; none if it cannot be started with the
 * session, as from a container.
 */
[[nodiscard]] std::vector<std::string> BackgroundCommand();

/** @brief Finds how to open the desktop app that came with this program.
 * @return Program and arguments, to which more can be added.
 */
[[nodiscard]] std::vector<std::string> DesktopCommand();

/** @brief Tells whether it starts with the session.
 * @return True if the user turned it on.
 */
[[nodiscard]] bool InBackground();

/** @brief Has it start with the session, and starts it now.
 * @throws std::runtime_error if that cannot be written.
 */
void TurnOnBackground();

/** @brief Stops it, and has it start no more.
 * @throws std::runtime_error if its file cannot be removed.
 */
void TurnOffBackground();

}  // namespace mandua::remind
