#pragma once

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mandua {

/** @brief Gets the name that the versions of a note share.
 *
 * What changed in two places at once is kept twice: as the note, and beside it
 * with `-conflict` or `-conflict-2` after its name.
 * @param id Note identifier, of any of them.
 * @return The one without the ending.
 */
[[nodiscard]] std::string SharedName(std::string_view id);

/** @brief Finds the notes that have more than one version.
 * @param ids Note identifiers.
 * @return How many versions there are, for each note that is one of several.
 */
[[nodiscard]] std::map<std::string, std::size_t> CountVersions(
    const std::vector<std::string>& ids);

/** @brief Finds the other versions of a note.
 * @param ids Note identifiers.
 * @param id One of them.
 * @return Those that share its name, first the one without the ending.
 */
[[nodiscard]] std::vector<std::string> OtherVersions(
    const std::vector<std::string>& ids, std::string_view id);

/** @brief Tells how many versions a note has, for a list.
 * @param count How many.
 * @return As in "2 versions".
 */
[[nodiscard]] std::string VersionsLabel(std::size_t count);

/** @brief Tells that the open note has other versions.
 * @param count How many there are.
 * @return Sentences.
 */
[[nodiscard]] std::string TellVersions(std::size_t count);

/** @brief Asks before keeping one version.
 * @param id The one to keep.
 * @param others What OtherVersions() gave.
 * @return A question, and what happens to the others.
 */
[[nodiscard]] std::pair<std::string, std::string> AskToKeep(
    std::string_view id, const std::vector<std::string>& others);

}  // namespace mandua
