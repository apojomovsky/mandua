#pragma once

#include <chrono>
#include <filesystem>
#include <vector>

#include "mandua/sync/devices.h"

namespace mandua::sync {

/** @brief Remembers a list of devices, to show it before the next answer.
 * @param root Notes directory.
 * @param key Vault that they share.
 * @param devices What the server answered.
 * @param now When it did.
 */
void KeepDevices(const std::filesystem::path& root, const VaultKey& key,
                 const std::vector<Device>& devices,
                 std::chrono::system_clock::time_point now);

/** @brief Gets the list that was remembered.
 * @param root Notes directory.
 * @param key Vault that they share.
 * @return Devices and since when they are known; this device alone if there is
 * no list of this vault.
 */
[[nodiscard]] DeviceListState KeptDevices(const std::filesystem::path& root,
                                          const VaultKey& key);

}  // namespace mandua::sync
