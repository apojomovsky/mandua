#pragma once

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mandua {

/** @brief What was moved to the trash at once. */
struct Trashed {
  /** @brief Identifier of the deletion. */
  std::string id;
  /** @brief Where it was: a file with its extension, or a folder. */
  std::string path;
  /** @brief Whether it is a folder. */
  bool folder = false;
  /** @brief Whether another device deleted it. */
  bool elsewhere = false;
  /** @brief When it came to the trash, if known. */
  std::optional<std::chrono::sys_seconds> deleted;
  /** @brief The day when it will be erased, if that is near. Only
   * Workspace::InTrash() tells it. */
  std::optional<std::chrono::year_month_day> leaves = {};
};

/** @brief Something that came back from the trash. */
struct BackFromTrash {
  /** @brief Where it is now: a file with its extension, or a folder. */
  std::string path;
  /** @brief Whether it is a folder. */
  bool folder = false;
  /** @brief Whether the same file was there already. */
  bool already = false;
};

/** @brief Moves a file or folder of the notes to the trash.
 *
 * Like all functions here that change files, it is called holding FilesMutex().
 * @param root Notes directory.
 * @param path Safe path of the file, with its extension, or of the folder.
 * @param elsewhere Whether another device deleted it.
 * @return Identifier of the deletion.
 * @throws std::runtime_error if it cannot be moved; then it stays.
 */
std::string MoveToTrash(const std::filesystem::path& root,
                        std::string_view path, bool elsewhere = false);

/** @brief Lists the trash, the latest deletion first.
 *
 * Takes in what earlier versions left there.
 * @param root Notes directory.
 * @return What can be restored.
 */
[[nodiscard]] std::vector<Trashed> ListTrash(const std::filesystem::path& root);

/** @brief Tells whether anything is in the trash, without listing it.
 * @param root Notes directory.
 * @return False if it is empty.
 */
[[nodiscard]] bool HasTrash(const std::filesystem::path& root);

/** @brief Puts back what a deletion moved to the trash.
 *
 * It goes where it was, or beside what has its name now.
 * @param root Notes directory.
 * @param id Identifier of the deletion.
 * @return Where it is, or an empty optional if it is not in the trash.
 * @throws std::runtime_error if it cannot be moved; then it stays.
 */
std::optional<BackFromTrash> RestoreFromTrash(const std::filesystem::path& root,
                                              std::string_view id);

/** @brief Erases for good what a deletion moved to the trash.
 * @param root Notes directory.
 * @param id Identifier of the deletion.
 * @return False if it is not in the trash.
 * @throws std::runtime_error if it cannot be erased.
 */
bool EraseFromTrash(const std::filesystem::path& root, std::string_view id);

}  // namespace mandua
