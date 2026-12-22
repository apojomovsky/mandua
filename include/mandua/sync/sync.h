#pragma once

#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "mandua/sync/remote.h"
#include "mandua/sync/vault.h"

namespace mandua::sync {

/** @brief What a device remembers to synchronize without asking again. */
struct DeviceConfig {
  /** @brief Server address. */
  std::string url;
  /** @brief Server token. */
  std::string token;
  /** @brief Whether unencrypted HTTP was accepted. */
  bool allow_http = false;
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

/** @brief Reads the remembered configuration.
 * @param root Notes directory.
 * @return Configuration, or an empty optional if the device was never set up.
 * @throws std::runtime_error if it cannot be read.
 */
[[nodiscard]] std::optional<DeviceConfig> LoadConfig(
    const std::filesystem::path& root);

/** @brief What a synchronization did, as paths relative to the notes. */
struct Report {
  /** @brief Changes sent to the server. */
  std::vector<std::string> uploaded;
  /** @brief Changes received. */
  std::vector<std::string> downloaded;
  /** @brief Files moved to the trash because they were deleted elsewhere. */
  std::vector<std::string> trashed;
  /** @brief Notes combining edits of both sides. */
  std::vector<std::string> merged;
  /** @brief Conflict copies holding this device's version. */
  std::vector<std::string> conflicts;
  /** @brief Explanations of files left for the next run. */
  std::vector<std::string> pending;
};

/** @brief Another process or interface is synchronizing the same folder. */
class Busy : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

/** @brief Brings a notes directory and a server to the same state.
 * @param root Notes directory.
 * @param remote Server to use.
 * @param key Unlocked vault.
 * @return What changed.
 * @throws std::runtime_error if the server fails, holds another vault or served
 * altered content, if another synchronization is running, or if every
 * synchronized file disappeared.
 */
Report Synchronize(const std::filesystem::path& root, Remote& remote,
                   const VaultKey& key);

}  // namespace mandua::sync
