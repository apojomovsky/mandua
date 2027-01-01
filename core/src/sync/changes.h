#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/sync/vault.h"

#include "sync/membership.h"
#include "sync/self.h"

namespace mandua::sync {

/** @brief What a change of key says. */
struct ChangeFacts {
  /** @brief Number of the key that it brings. */
  std::uint32_t number = 0;
  /** @brief Hash of the change that it follows. */
  std::string before;
  /** @brief Device that was removed; may be empty. */
  std::string removed;
  /** @brief Device that made it; empty if somebody with the passphrase did. */
  std::string by;
  /** @brief Memberships of those that stay, by their identifiers. */
  std::map<std::string, std::string> stay;
  /** @brief Whether it is of version 0.1.1, sealed with X25519 alone. */
  bool earlier = false;
};

/** @brief Reads a change, if a device that somebody with the passphrase let in
 * made it. Needs no key, so the server can do it.
 * @param vault_id Vault.
 * @param joining Public half of the joining key.
 * @param change Change.
 * @return Nothing if it is anything else.
 */
std::optional<ChangeFacts> ReadChange(std::string_view vault_id,
                                      std::string_view joining,
                                      std::string_view change);

/** @brief Reads a change of version 0.1.0, without believing it.
 * @param change Change.
 * @return Nothing if it is not one; its memberships are empty.
 */
std::optional<ChangeFacts> EarlierFacts(std::string_view change);

/** @brief Tells whether the last key was sealed as earlier versions did.
 * @param key Vault.
 * @return False also if no device was ever removed.
 */
bool EndsEarlier(const VaultKey& key);

/** @brief Gets who was ever removed, by the changes that were taken.
 * @param key Vault.
 * @return Identifiers.
 */
std::set<std::string> RemovedFrom(const VaultKey& key);

/** @brief Removes a device: makes the next key, for those that stay.
 * @param key Vault, with all its keys.
 * @param signer Device that removes, one of those that stay; or the joining
 * key.
 * @param staying Memberships of the devices that get the new key.
 * @param removed Identifier of the one that does not; may be empty.
 * @return Signed change.
 * @throws std::runtime_error if a membership is not good.
 */
std::string MakeChange(const VaultKey& key, const Self& signer,
                       const std::vector<std::string>& staying,
                       std::string_view removed);

/** @brief Takes the next change, as a device.
 * @param key Vault up to the change before.
 * @param change Change.
 * @param self This device.
 * @return The vault with one key more, which is empty if what was sealed for
 * this device is not the key that the change says. A later one may bring it.
 * @throws std::runtime_error if it is altered, out of order, badly signed, or
 * keeps a device that was removed.
 */
VaultKey TakeChange(const VaultKey& key, std::string_view change,
                    const Self& self);

/** @brief Takes the next change with the secret of the lock, when connecting.
 * Also those of versions 0.1.0 and 0.1.1, as long as no later one came.
 * @param key Vault up to the change before.
 * @param change Change.
 * @param lock_secret Secret half of the lock.
 * @return As the other.
 * @throws std::runtime_error as the other.
 */
VaultKey TakeChange(const VaultKey& key, std::string_view change,
                    std::string_view lock_secret);

/** @brief Checks that a device of the vault removed this one.
 * @param key Vault.
 * @param change What the server gave as the reason to refuse this device.
 * @param id This device.
 * @return Whether it says so and only a device of the vault can have made it.
 */
bool TellsRemoval(const VaultKey& key, std::string_view change,
                  std::string_view id);

}  // namespace mandua::sync
