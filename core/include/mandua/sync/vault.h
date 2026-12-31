#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/sync/remote.h"

namespace mandua::sync {

/** @brief Cost of deriving a key from a passphrase. */
struct KdfCost {
  /** @brief Argon2id passes. */
  std::uint64_t operations = 3;
  /** @brief Argon2id memory in bytes. */
  std::uint64_t memory = 256U << 20U;
};

/** @brief An unlocked vault. */
struct VaultKey {
  /** @brief Identifier of the vault. */
  std::string vault_id;
  /** @brief Secret bytes that never change: names of objects come from them,
   * and the first key of their contents. */
  std::string key;
  /** @brief Public half of the lock, which the passphrase opens. */
  std::string lock = {};
  /** @brief Keys of the contents from the second on, one for each device that
   * was removed. One is empty if what came was not a key. */
  std::vector<std::string> later = {};
  /** @brief The changes that brought them, in the same order. They are kept to
   * give them back to a server that was restored from a backup. */
  std::vector<std::string> changes = {};
  /** @brief Public half of the key that lets devices in, which only the
   * passphrase gives. Empty if this device has not been asked for it since
   * version 0.1.0. */
  std::string joining = {};
  /** @brief What shows that this device was let in; empty as before. */
  std::string membership = {};
};

/** @brief Gets the number of the key that encrypts what is new.
 * @param key Unlocked vault.
 * @return Number, from 1 on.
 */
[[nodiscard]] std::uint32_t KeyNumber(const VaultKey& key);

/** @brief Gets the number of the key that something was sealed with.
 * @param sealed Sealed bytes.
 * @return Number; 1 also for what earlier versions sealed.
 */
[[nodiscard]] std::uint32_t KeyNumberOf(std::string_view sealed);

/** @brief Gets the last change of key.
 * @param key Unlocked vault.
 * @return Change; empty if there was none.
 */
[[nodiscard]] std::string LastChange(const VaultKey& key);

/** @brief Gets what tells a change of key apart.
 * @param change Change; possibly empty, for none.
 * @return 16 bytes.
 */
[[nodiscard]] std::string ChangeHash(std::string_view change);

/** @brief The passphrase or recovery key does not open the vault. */
class WrongSecret : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

/** @brief The device needs a key that it does not have yet. */
class KeysChanged : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

/** @brief A vault just created. */
struct NewVault {
  /** @brief Unlocked vault. */
  VaultKey key;
  /** @brief Key to show once; it unlocks the vault without the passphrase. */
  std::string recovery_key;
};

/** @brief Creates the vault of an empty server.
 * @param remote Server to use.
 * @param passphrase At least 8 bytes.
 * @param cost Cost of the passphrase derivation.
 * @param lock_secret Gets the secret half of the lock, not to be kept; may be
 * null.
 * @return The unlocked vault and its recovery key.
 * @throws std::invalid_argument if the passphrase is too short.
 * @throws std::runtime_error if the server already has a vault or fails.
 */
[[nodiscard]] NewVault CreateVault(Remote& remote, std::string_view passphrase,
                                   KdfCost cost = {},
                                   std::string* lock_secret = nullptr);

/** @brief Unlocks the vault of a server.
 * @param remote Server to use.
 * @param secret Passphrase or recovery key.
 * @param last Hash of a change of key that must be among those of the server;
 * empty if none is known.
 * @param lock_secret As in CreateVault.
 * @return The unlocked vault with all its keys.
 * @throws std::runtime_error if there is no vault, the secret is wrong, the
 * server hides a change or it fails.
 */
[[nodiscard]] VaultKey UnlockVault(Remote& remote, std::string_view secret,
                                   std::string_view last = {},
                                   std::string* lock_secret = nullptr);

/** @brief Gets the identifier under which a file is stored.
 * @param key Unlocked vault.
 * @param path Path relative to the notes directory.
 * @return Keyed hash that reveals nothing about the path.
 */
[[nodiscard]] std::string ObjectId(const VaultKey& key, std::string_view path);

/** @brief Encrypts and authenticates the content of an object.
 * @param key Unlocked vault.
 * @param object_id Identifier bound to the result.
 * @param plaintext Bytes to protect.
 * @return Sealed bytes.
 */
[[nodiscard]] std::string Seal(const VaultKey& key, std::string_view object_id,
                               std::string_view plaintext);

/** @brief Reverses Seal.
 * @param key Unlocked vault.
 * @param object_id Identifier the bytes were sealed for.
 * @param sealed Sealed bytes.
 * @return Original bytes.
 * @throws KeysChanged if they were sealed with a later key.
 * @throws std::runtime_error if they were altered, moved or sealed with another
 * key.
 */
[[nodiscard]] std::string Unseal(const VaultKey& key,
                                 std::string_view object_id,
                                 std::string_view sealed);

}  // namespace mandua::sync
