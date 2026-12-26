#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace mandua {

/** @brief A folder or file that can be picked. */
struct FolderEntry {
  /** @brief Name within the folder. */
  std::string name;
  /** @brief Bytes of a file. */
  std::uintmax_t size = 0;
  /** @brief Whether it is a folder. */
  bool folder = false;
};

/** @brief Lists a folder of any place, not only of the notes.
 * @param folder Folder to read.
 * @return Folders and then regular files, by name. Pipes, devices and broken
 * links are left out.
 * @throws std::runtime_error if it cannot be read.
 */
[[nodiscard]] std::vector<FolderEntry> ListFolder(
    const std::filesystem::path& folder);

/** @brief Reads a file to add to the notes.
 * @param file File of any place.
 * @return Its bytes.
 * @throws std::runtime_error if it is too large or cannot be read.
 */
[[nodiscard]] std::string ReadForNote(const std::filesystem::path& file);

/** @brief Writes a size for people.
 * @param bytes Number of bytes.
 * @return Size such as `12 KB`.
 */
[[nodiscard]] std::string SizeText(std::uintmax_t bytes);

}  // namespace mandua
