#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/sync/vault.h"

#include "sync/self.h"

namespace mandua::sync {

/** @brief A device that a change of key says that stays. */
struct Member {
  /** @brief Its identifier. */
  std::string id;
  /** @brief Its public key. */
  std::string public_key;
};

/** @brief What a change of key says, to whoever holds no key. */
struct ChangeFacts {
  /** @brief Number of the key that it brings. */
  std::uint32_t number = 0;
  /** @brief Device that was removed. */
  std::string removed;
  /** @brief Device that removed it. */
  std::string by;
};

/** @brief Reads what a change says, without believing it.
 * @param change Change.
 * @return Nothing if it is not one.
 */
std::optional<ChangeFacts> ReadChange(std::string_view change);

/** @brief Gets who stays, by the last change that was taken.
 * @param key Vault.
 * @return Devices; none if there was no change.
 */
std::vector<Member> Members(const VaultKey& key);

/** @brief Removes a device: makes the next key, for those that stay.
 * @param key Vault, with all its keys.
 * @param self Device that removes, one of those that stay.
 * @param staying Devices that get the new key.
 * @param removed Identifier of the one that does not.
 * @return Signed change.
 */
std::string MakeChange(const VaultKey& key, const Self& self,
                       const std::vector<Member>& staying,
                       std::string_view removed);

/** @brief Takes the next change, as a device.
 * @param key Vault up to the change before.
 * @param change Change.
 * @param self This device.
 * @return The vault with one key more.
 * @throws std::runtime_error if it is altered, out of order, badly signed or
 * not for this device.
 */
VaultKey TakeChange(const VaultKey& key, std::string_view change,
                    const Self& self);

/** @brief Takes the next change with the secret of the lock, when connecting.
 * @param key Vault up to the change before.
 * @param change Change.
 * @param lock_secret Secret half of the lock.
 * @return The vault with one key more.
 * @throws std::runtime_error if it is altered or out of order.
 */
VaultKey TakeChange(const VaultKey& key, std::string_view change,
                    std::string_view lock_secret);

/** @brief Checks that a device of the vault removed this one.
 * @param key Vault.
 * @param change What the server gave as the reason to refuse this device.
 * @param id This device.
 * @return Whether it says so and only somebody with the vault can have made it.
 */
bool TellsRemoval(const VaultKey& key, std::string_view change,
                  std::string_view id);

}  // namespace mandua::sync
