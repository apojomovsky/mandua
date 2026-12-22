#pragma once

#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace mandua {

/** @brief Tells whether a path may name a file inside the notes directory.
 *
 * Such a path is UTF-8, relative, separated by `/`, and has no hidden or empty
 * part, backslash or control character.
 * @param path Path to check.
 * @return True if the path is safe to use below the notes directory.
 */
[[nodiscard]] bool IsSafeRelativePath(std::string_view path);

/** @brief Converts UTF-8 text to a filesystem path.
 * @param text UTF-8 path.
 * @return Native path.
 */
[[nodiscard]] std::filesystem::path PathFromUtf8(std::string_view text);

/** @brief Serializes writers of note files within this process.
 *
 * Held while checking a file and then replacing it, so that a save and a
 * background synchronization cannot overwrite each other.
 * @return The lock.
 */
[[nodiscard]] std::mutex& FilesMutex();

/** @brief Reads the lines of a small text file.
 * @param path File to read.
 * @return Lines without their endings, skipping empty ones; none if the file
 * cannot be read.
 */
[[nodiscard]] std::vector<std::string> ReadLines(
    const std::filesystem::path& path);

/** @brief Replaces a file so readers see the old or new bytes, never a mix.
 * @param destination File to write; missing folders are created.
 * @param bytes Exact contents.
 * @throws std::runtime_error if the file cannot be written.
 */
void WriteFileAtomically(const std::filesystem::path& destination,
                         std::string_view bytes);

}  // namespace mandua
