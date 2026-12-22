#pragma once

#include <filesystem>

namespace mandua {

/** @brief User preferences shared by the interfaces. */
struct Settings {
  /** @brief Whether editors use modal Vim keys. */
  bool vim_mode = false;
};

/** @brief Reads the preferences kept in a notes directory.
 * @param root Notes directory.
 * @return Stored preferences, or the defaults if there are none.
 */
[[nodiscard]] Settings LoadSettings(const std::filesystem::path& root);

/** @brief Stores the preferences in a notes directory.
 * @param root Notes directory.
 * @param settings Preferences to store.
 * @throws std::runtime_error if they cannot be written.
 */
void SaveSettings(const std::filesystem::path& root, const Settings& settings);

}  // namespace mandua
