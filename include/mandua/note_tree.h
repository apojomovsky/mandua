#pragma once

#include <set>
#include <string>
#include <string_view>
#include <vector>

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
};

/** @brief Builds the visible rows of a folder tree.
 * @param ids Note identifiers in tree order, as returned by Workspace::Notes,
 * or with empty folders, ending in `/`, as returned by Workspace::Tree.
 * @param collapsed Folder paths whose contents are hidden.
 * @return Folder and note rows in display order.
 */
[[nodiscard]] std::vector<TreeRow> BuildTree(
    const std::vector<std::string>& ids,
    const std::set<std::string>& collapsed = {});

/** @brief Unfolds the folders around a note or folder.
 * @param collapsed Folder paths whose contents are hidden.
 * @param path Note identifier or folder path to make visible.
 */
void RevealPath(std::set<std::string>& collapsed, std::string_view path);

/** @brief Keeps folders folded after one was moved.
 * @param collapsed Folder paths whose contents are hidden.
 * @param from Previous path of the moved folder.
 * @param to Its new path.
 */
void MoveCollapsed(std::set<std::string>& collapsed, std::string_view from,
                   std::string_view to);

/** @brief Ranks identifiers that contain the query's characters in order.
 * @param ids Candidate identifiers.
 * @param query Characters to find; ASCII case and spaces are ignored.
 * @return Matches, best first; all identifiers for an empty query.
 */
[[nodiscard]] std::vector<std::string> FuzzyFilter(
    const std::vector<std::string>& ids, std::string_view query);

}  // namespace mandua
