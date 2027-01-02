#pragma once

#include <chrono>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "mandua/sync/connection.h"
#include "mandua/sync/remote.h"
#include "mandua/sync/vault.h"

namespace mandua::sync {

/** @brief What a device remembers to synchronize without asking again. */
struct DeviceConfig {
  /** @brief The server. */
  ServerAccess server;
  /** @brief Unlocked vault. */
  VaultKey key;
};

/** @brief Remembers a configuration, readable only by its owner.
 *
 * Changing to another vault forgets what was synchronized with the previous
 * one.
 * @param root Notes directory.
 * @param config Configuration to keep.
 * @throws std::runtime_error if it cannot be written.
 */
void SaveConfig(const std::filesystem::path& root, const DeviceConfig& config);

/** @brief Gets when a folder was last the same as on its server.
 * @param root Notes directory.
 * @return Time, or an empty optional if it never was.
 * @throws std::runtime_error if it cannot be read.
 */
[[nodiscard]] std::optional<std::chrono::system_clock::time_point>
LastSynchronized(const std::filesystem::path& root);

/** @brief Reads the remembered configuration.
 * @param root Notes directory.
 * @return Configuration, or an empty optional if the device was never set up.
 * @throws std::runtime_error if it cannot be read.
 */
[[nodiscard]] std::optional<DeviceConfig> LoadConfig(
    const std::filesystem::path& root);

/** @brief A file that is not the same here as on the server, and why. */
struct LeftFile {
  /** @brief Path relative to the notes; empty if nobody can tell. */
  std::string path;
  /** @brief The reason, as sentences for people. */
  std::string reason;
  /** @brief Whether the next run settles it, without anybody doing anything. */
  bool passing = false;

  /** @brief Compares by path first.
   * @param other File to compare with.
   * @return Order.
   */
  auto operator<=>(const LeftFile& other) const = default;
};

/** @brief Puts a file that was left out in a line.
 * @param file The file.
 * @return Its path and the reason.
 */
[[nodiscard]] std::string InALine(const LeftFile& file);

/** @brief A file that another device deleted, which is in the trash here. */
struct Removal {
  /** @brief Where it was, relative to the notes, with its extension. */
  std::string path;
  /** @brief Its deletion, as in Trashed::id. */
  std::string deletion;
  /** @brief Name of the device that deleted it; empty if not known. */
  std::string by;
};

/** @brief What a synchronization did, as paths relative to the notes. */
struct Report {
  /** @brief Changes sent to the server. */
  std::vector<std::string> uploaded;
  /** @brief Changes received. */
  std::vector<std::string> downloaded;
  /** @brief Files moved to the trash because they were deleted elsewhere. */
  std::vector<std::string> trashed;
  /** @brief Those of them that did not only change their name. */
  std::vector<Removal> removals;
  /** @brief Notes combining edits of both sides. */
  std::vector<std::string> merged;
  /** @brief Conflict copies holding this device's version. */
  std::vector<std::string> conflicts;
  /** @brief Files that were left out, each once. */
  std::vector<LeftFile> pending;
  /** @brief Revision up to which everything on the server is known. */
  std::int64_t cursor = 0;
};

/** @brief Another process or interface is synchronizing the same folder. */
class Busy : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

/** @brief How far a synchronization is; receiving comes before sending. */
struct Progress {
  /** @brief Whether files here are being looked at and sent. */
  bool sending = false;
  /** @brief Files done in this half. */
  std::size_t done = 0;
  /** @brief Files of this half. */
  std::size_t total = 0;
};

/** @brief Receives the progress of a synchronization. */
using ProgressListener = std::function<void(const Progress&)>;

/** @brief Tells whether a folder has anything to synchronize.
 * @param root Notes directory.
 * @return True if it holds a file that is not hidden.
 */
[[nodiscard]] bool HoldsFiles(const std::filesystem::path& root);

/** @brief Counts the files that changed here since the last synchronization.
 * @param root Notes directory.
 * @return How many were written, changed or deleted.
 * @throws std::runtime_error if the folder cannot be read.
 */
[[nodiscard]] std::size_t CountUnsent(const std::filesystem::path& root);

/** @brief Brings a notes directory and a server to the same state.
 * @param root Notes directory.
 * @param remote Server to use.
 * @param key Unlocked vault.
 * @param progress Told before each file; may be empty.
 * @return What changed.
 * @throws std::runtime_error if the server fails, holds another vault or served
 * altered content, if another synchronization is running, or if every
 * synchronized file disappeared.
 */
Report Synchronize(const std::filesystem::path& root, Remote& remote,
                   const VaultKey& key, const ProgressListener& progress = {});

/** @brief Makes a folder one that was never connected. Its notes stay, and
 * nobody is told. See LeaveDevices.
 * @param root Notes directory.
 * @throws Busy if it is being synchronized.
 * @throws std::runtime_error if the disk fails.
 */
void Disconnect(const std::filesystem::path& root);

}  // namespace mandua::sync
