#pragma once

#include <filesystem>

namespace mandua {

/** @brief Gets the file with what the program remembers about this computer.
 * @return `mandua/config` in the configuration directory of the user.
 */
[[nodiscard]] std::filesystem::path ConfigPath();

/** @brief Gets the directory of what this computer must not share.
 * @return `mandua` in the state directory of the user.
 */
[[nodiscard]] std::filesystem::path StateDirectory();

/** @brief Gets the folder of notes used when none is named.
 * @return The one remembered, or `mandua-notes` in the home directory.
 */
[[nodiscard]] std::filesystem::path NotesFolder();

/** @brief Remembers a folder of notes, for every program of this user.
 * @param folder Folder; made absolute.
 * @throws std::runtime_error if it cannot be written down.
 */
void RememberNotesFolder(const std::filesystem::path& folder);

}  // namespace mandua
