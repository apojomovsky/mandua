#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/note_order.h"

namespace mandua {

/** @brief One visible line of the note tree. */
struct TreeRow {
  /** @brief Note identifier, or the folder path for folders. */
  std::string path;
  /** @brief Last path component. */
  std::string name;
  /** @brief Number of enclosing folders. */
  int depth;
  /** @brief True for folders. */
  bool folder;
  /** @brief How many versions the note has, if it changed in several places at
   * once; see CountVersions(). Otherwise 0. */
  std::size_t versions = 0;
  /** @brief When it changed, a folder with its newest note, if it is known. */
  std::optional<std::filesystem::file_time_type> changed = {};
};

/** @brief Builds the visible rows of a folder tree.
 * @param ids Note identifiers in tree order, as returned by Workspace::Notes,
 * or with empty folders, ending in `/`, as returned by Workspace::Tree.
 * @param collapsed Folder paths whose contents are hidden.
 * @param dates Dates to give to the rows, as in ListedNotes; may be none.
 * @return Folder and note rows in display order.
 */
[[nodiscard]] std::vector<TreeRow> BuildTree(
    const std::vector<std::string>& ids,
    const std::set<std::string>& collapsed = {}, const NoteDates& dates = {});

/** @brief Unfolds the folders around a note or folder.
 * @param collapsed Folder paths whose contents are hidden.
 * @param path Note identifier or folder path to make visible.
 */
void RevealPath(std::set<std::string>& collapsed, std::string_view path);

/** @brief Lists every folder.
 * @param ids Note identifiers, with empty folders or not, as for BuildTree.
 * @return Their paths, also of those inside others.
 */
[[nodiscard]] std::set<std::string> AllFolders(
    const std::vector<std::string>& ids);

/** @brief A folder where notes can go. */
struct FolderChoice {
  /** @brief Its path; empty for the top level. */
  std::string path;
  /** @brief What to show. */
  std::string label;
  /** @brief Whether it would be created. */
  bool created = false;
};

/** @brief Offers the folders where some notes can go.
 * @param ids Note identifiers, with empty folders, as for BuildTree.
 * @param moving The notes. A folder that has them all is not offered.
 * @param query Words to find, or the path of a new folder.
 * @return The best first.
 */
[[nodiscard]] std::vector<FolderChoice> FoldersFor(
    const std::vector<std::string>& ids, const std::vector<std::string>& moving,
    std::string_view query);

/** @brief Tells where notes went.
 * @param count How many.
 * @param folder Path of the folder; empty for the top level.
 * @return Text to show.
 */
[[nodiscard]] std::string AboutMove(std::size_t count, std::string_view folder);

/** @brief Gets the folders that were left folded on this device.
 * @param root Notes directory.
 * @return Folder paths; some may no longer exist.
 */
[[nodiscard]] std::set<std::string> FoldedFolders(
    const std::filesystem::path& root);

/** @brief Remembers the folders that are folded; failing to is not an error.
 * @param root Notes directory.
 * @param collapsed Folder paths whose contents are hidden.
 */
void KeepFoldedFolders(const std::filesystem::path& root,
                       const std::set<std::string>& collapsed);

/** @brief Keeps folders folded after one was moved.
 * @param collapsed Folder paths whose contents are hidden.
 * @param from Previous path of the moved folder.
 * @param to Its new path.
 */
void MoveCollapsed(std::set<std::string>& collapsed, std::string_view from,
                   std::string_view to);

}  // namespace mandua
