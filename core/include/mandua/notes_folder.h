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

/** @brief Tells whether a folder has the notes used when none is named.
 * @param folder Folder.
 * @return True if it needs no mention.
 */
[[nodiscard]] bool IsNotesFolder(const std::filesystem::path& folder);

/** @brief Remembers a folder of notes, for every program of this user.
 * @param folder Folder; made absolute.
 * @throws std::runtime_error if it cannot be written down.
 */
void RememberNotesFolder(const std::filesystem::path& folder);

/** @brief Gets the folder where files for others go.
 * @return The one remembered if it is still there, or the one for documents of
 * the user, or the home directory.
 */
[[nodiscard]] std::filesystem::path ExportFolder();

/** @brief Remembers the folder where files for others go.
 * @param folder Folder; made absolute.
 * @throws std::runtime_error if it cannot be written down.
 */
void RememberExportFolder(const std::filesystem::path& folder);

}  // namespace mandua
