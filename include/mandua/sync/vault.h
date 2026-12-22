#pragma once

#include <string>
#include <string_view>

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
  /** @brief Secret key bytes. */
  std::string key;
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
 * @return The unlocked vault and its recovery key.
 * @throws std::invalid_argument if the passphrase is too short.
 * @throws std::runtime_error if the server already has a vault or fails.
 */
[[nodiscard]] NewVault CreateVault(Remote& remote, std::string_view passphrase,
                                   KdfCost cost = {});

/** @brief Unlocks the vault of a server.
 * @param remote Server to use.
 * @param secret Passphrase or recovery key.
 * @return The unlocked vault.
 * @throws std::runtime_error if there is no vault, the secret is wrong or the
 * server fails.
 */
[[nodiscard]] VaultKey UnlockVault(Remote& remote, std::string_view secret);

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
 * @throws std::runtime_error if they were altered, moved or sealed with another
 * key.
 */
[[nodiscard]] std::string Unseal(const VaultKey& key,
                                 std::string_view object_id,
                                 std::string_view sealed);

}  // namespace mandua::sync
