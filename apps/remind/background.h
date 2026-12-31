#pragma once

#include <filesystem>
#include <string>
#include <string_view>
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

/** @brief Tells whether a program can start with the session.
 * @return False in a container, whose paths are not those of the computer.
 */
[[nodiscard]] bool CanStartWithSession();

/** @brief Tells whether a program starts with the session.
 * @param name Name of its file, without the extension.
 * @return False also if the desktop has it turned off.
 */
[[nodiscard]] bool StartsWithSession(std::string_view name);

/** @brief Has a program start with the session, not now.
 * @param name Name of its file, without the extension.
 * @param title Name for people.
 * @param command Program and arguments.
 * @throws std::runtime_error if that cannot be written.
 */
void StartWithSession(std::string_view name, const std::string& title,
                      const std::vector<std::string>& command);

/** @brief Has a program start with the session no more.
 * @param name Name of its file, without the extension.
 * @throws std::runtime_error if its file cannot be removed.
 */
void DoNotStartWithSession(std::string_view name);

}  // namespace mandua::remind
