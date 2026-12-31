#pragma once

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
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

/** @brief Replaces a small text file that is only a convenience.
 *
 * It does not wait for the disk, and failing to write is not an error, as
 * losing it does no harm. Never for what somebody wrote.
 * @param path File, whose folder is made if needed.
 * @param lines Lines without their endings.
 */
void WriteLines(const std::filesystem::path& path,
                const std::vector<std::string>& lines);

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

/** @brief Something could not be written, told in words for people. */
class WriteError : public std::filesystem::filesystem_error {
 public:
  /** @brief Creates the error.
   * @param file What was being written.
   * @param code What the system says.
   */
  WriteError(const std::filesystem::path& file, std::error_code code);

  /** @brief Tells why, to go on a sentence.
   * @return Such as "the disk is full".
   */
  [[nodiscard]] const char* what() const noexcept override {
    return why_.c_str();
  }

 private:
  std::string why_;
};

/** @brief Tells that a note is not saved, and that it is tried again.
 * @param id Note.
 * @param why What went wrong, as WriteError says it.
 * @return Sentence.
 */
[[nodiscard]] std::string NotSaved(std::string_view id, std::string_view why);

/** @brief Pause before trying again to save what could not be saved. */
inline constexpr int kSaveAgainMilliseconds = 4000;

/** @brief Keeps a folder that has notes from being made again if it goes, as
 * when its disk is not connected; see CreateFolders(). It lasts until the
 * program ends.
 * @param root Folder.
 */
void GuardFolder(const std::filesystem::path& root);

/** @brief Lets a folder be made again, as somebody chose it as it is.
 * @param root Folder.
 */
void ReleaseFolder(const std::filesystem::path& root);

/** @brief Tells whether a folder that had something is gone. An empty one
 * counts, as systems leave one where a disk is not connected.
 * @param root Folder.
 * @return True if there is nothing there.
 */
[[nodiscard]] bool IsGone(const std::filesystem::path& root);

/** @brief Creates a folder and those above it.
 * @param folder Folder.
 * @throws WriteError if it cannot be, or it is in one that GuardFolder() keeps
 * and is gone.
 */
void CreateFolders(const std::filesystem::path& folder);

/** @brief Waits until what was written in a file is on the disk.
 *
 * Without this a power cut could leave an empty file with the name of a note.
 * @param file File, not open for writing any more.
 * @throws std::filesystem::filesystem_error if the disk fails. A disk that
 * cannot tell is not an error.
 */
void FlushFile(const std::filesystem::path& file);

/** @brief Replaces a file so readers see the old or new bytes, never a mix,
 * also after a power cut.
 * @param destination File to write; missing folders are created.
 * @param bytes Exact contents.
 * @param changed When they were last changed, for SetChangedAt(); now if empty.
 * @throws WriteError if the file cannot be written.
 */
void WriteFileAtomically(const std::filesystem::path& destination,
                         std::string_view bytes,
                         std::optional<std::int64_t> changed = std::nullopt);

}  // namespace mandua
