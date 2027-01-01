#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace mandua::sync {

/** @brief The server's database inside its data directory.
 * @param directory Data directory.
 * @return Path of the database.
 */
[[nodiscard]] std::filesystem::path ServerDatabase(
    const std::filesystem::path& directory);

/** @brief The file that says that nobody uses a server yet, as it was only
 * prepared. See HttpServer::LetItBeFound.
 * @param directory Data directory.
 * @return Path of the file, which may not be there.
 */
[[nodiscard]] std::filesystem::path WaitingFile(
    const std::filesystem::path& directory);

/** @brief Keeps a data directory for one server, until destroyed. */
class DataLock {
 public:
  /** @brief Claims a directory, creating it if missing.
   * @param directory Data directory.
   * @throws Busy if it is in use.
   * @throws std::runtime_error if it cannot be written.
   */
  explicit DataLock(const std::filesystem::path& directory);

  /** @brief Releases the directory. */
  ~DataLock();

 private:
  /** @brief The lock, which the system also releases after a crash. */
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/** @brief Tells why data in a directory would not outlive its container.
 * @param mountinfo Contents of `/proc/self/mountinfo`.
 * @param directory Absolute data directory.
 * @return Explanation, or an empty string if a real directory is mounted there.
 */
[[nodiscard]] std::string MountProblem(std::string_view mountinfo,
                                       std::string_view directory);

/** @brief Copies the database while a server may be using it.
 *
 * The previous copy is replaced only once the new one is complete.
 * @param directory Data directory.
 * @return The copy, `backup.sqlite` in the same directory.
 * @throws std::runtime_error if there is no database or the copy fails.
 */
std::filesystem::path BackUp(const std::filesystem::path& directory);

/** @brief Puts a backup in place of the database, which is kept aside.
 * @param directory Data directory, not in use by a server.
 * @param backup File made by BackUp.
 * @param forgets Set to whether removals made after the backup may be
 * forgotten, as the previous database could not be read; may be null.
 * @return Where the previous database is now; empty if there was none.
 * @throws std::runtime_error if the directory is in use or the file is not a
 * sound backup; nothing changes then.
 */
std::filesystem::path Restore(const std::filesystem::path& directory,
                              const std::filesystem::path& backup,
                              bool* forgets = nullptr);

}  // namespace mandua::sync
