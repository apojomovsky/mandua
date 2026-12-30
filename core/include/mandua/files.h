#pragma once

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mandua {

/** @brief Tells whether a path may name a file inside the notes directory.
 *
 * Such a path is UTF-8, relative, separated by `/`, and has no hidden or empty
 * part, backslash or control character. On Windows, it is also one that
 * AllowedOnWindows() accepts.
 * @param path Path to check.
 * @return True if the path is safe to use below the notes directory.
 */
[[nodiscard]] bool IsSafeRelativePath(std::string_view path);

/** @brief Tells whether Windows can have a file with this name. It takes some
 * for other things: `a:b` is a part of the file `a`, and `CON` is a device.
 * @param path Path separated by `/`.
 * @return False if any part of it is not allowed.
 */
[[nodiscard]] bool AllowedOnWindows(std::string_view path);

/** @brief Converts UTF-8 text to a filesystem path.
 * @param text UTF-8 path.
 * @return Native path.
 */
[[nodiscard]] std::filesystem::path PathFromUtf8(std::string_view text);

/** @brief Gets the path a file of the notes has outside a container.
 *
 * See Places::shown_notes.
 * @param root Notes directory as the app sees it.
 * @param relative Path below it; may be empty.
 * @return Absolute path for the user and other programs.
 */
[[nodiscard]] std::filesystem::path HostPath(
    const std::filesystem::path& root, const std::filesystem::path& relative);

/** @brief Gets a path as people write it, with `~` for the home directory.
 * @param path Absolute path outside the container.
 * @return UTF-8 text.
 */
[[nodiscard]] std::string ShortPath(const std::filesystem::path& path);

/** @brief Reads a path as somebody types it.
 * @param typed Path in UTF-8, where `~` is the home directory.
 * @return The path, absolute.
 */
[[nodiscard]] std::filesystem::path TypedPath(std::string_view typed);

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

/** @brief Tells when the contents of a file last changed.
 * @param file File.
 * @return Milliseconds since 1970, or empty if that cannot be known.
 */
[[nodiscard]] std::optional<std::int64_t> ChangedAt(
    const std::filesystem::path& file);

/** @brief Gives a file the date on which it was changed elsewhere. One that
 * cannot be, as in the future, is ignored, and so is a file that does not let.
 * @param file File.
 * @param changed Milliseconds since 1970.
 */
void SetChangedAt(const std::filesystem::path& file, std::int64_t changed);

/** @brief Replaces a file so readers see the old or new bytes, never a mix.
 * @param destination File to write; missing folders are created.
 * @param bytes Exact contents.
 * @param changed When they were last changed, for SetChangedAt(); now if empty.
 * @throws std::runtime_error if the file cannot be written.
 */
void WriteFileAtomically(const std::filesystem::path& destination,
                         std::string_view bytes,
                         std::optional<std::int64_t> changed = std::nullopt);

}  // namespace mandua
