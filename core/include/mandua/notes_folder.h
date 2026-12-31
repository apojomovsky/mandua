#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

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

/** @brief Remembers that a folder has notes, so that it is missed if it goes,
 * and keeps it from being made again; see GuardFolder(). One that has nothing
 * is not remembered. It never fails, as it only helps.
 * @param folder Folder that is open.
 */
void KeepNotesFolder(const std::filesystem::path& folder);

/** @brief Tells whether a folder that had notes is not there, as when its disk
 * is not connected.
 * @param folder Folder.
 * @return False for one that was never open.
 */
[[nodiscard]] bool IsMissing(const std::filesystem::path& folder);

/** @brief Tells that a folder is missing, for somebody who fears for notes.
 * @param folder Folder.
 * @return Sentences.
 */
[[nodiscard]] std::string TellMissing(const std::filesystem::path& folder);

/** @brief Looks at a folder somebody wants for notes, without changing it.
 * @param folder Folder.
 * @return How many notes it has.
 * @throws std::invalid_argument if it is not a folder, or it is the home
 * directory or the whole disk, which hold much more than notes.
 */
[[nodiscard]] std::size_t LookAtFolder(const std::filesystem::path& folder);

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

/** @brief Gets what files for others were last made for.
 * @return What was given to RememberExportProfile(), or empty.
 */
[[nodiscard]] std::string ExportProfile();

/** @brief Remembers what files for others are made for.
 * @param profile One word.
 * @throws std::runtime_error if it cannot be written down.
 */
void RememberExportProfile(std::string_view profile);

}  // namespace mandua
