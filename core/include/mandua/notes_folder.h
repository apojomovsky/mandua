#pragma once

#include <filesystem>

namespace mandua {

/** @brief Gets the file with what the program remembers about this device.
 * @return `config` in its folder; see Places.
 */
[[nodiscard]] std::filesystem::path ConfigPath();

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
