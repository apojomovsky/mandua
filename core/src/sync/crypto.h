#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "mandua/sync/vault.h"

namespace mandua::sync {

/** @brief Views @p text as the unsigned bytes libsodium wants. */
inline const unsigned char* Bytes(std::string_view text) {
  return reinterpret_cast<const unsigned char*>(text.data());
}
/** @brief Views @p text as writable unsigned bytes. */
inline unsigned char* Bytes(std::string& text) {
  return reinterpret_cast<unsigned char*>(text.data());
}

/** @brief Initializes libsodium; safe to call repeatedly. */
void Initialize();
/** @brief Returns @p size random bytes. */
std::string RandomBytes(std::size_t size);
/** @brief Encodes @p bytes in lowercase hexadecimal. */
std::string Hex(std::string_view bytes);
/** @brief Decodes hexadecimal; throws if it is anything else. */
std::string Unhex(const std::string& hex);
/** @brief Returns the BLAKE2b hash of @p data, keyed when @p key is given. */
std::string Hash(std::string_view data, std::string_view key);
/** @brief Returns the key that proves a change of @p key, which only devices
 * know. */
std::string ProofKey(const VaultKey& key);
/** @brief Returns the key that proves that who changes @p key was not removed
 * before, as it comes from the last key of the contents. */
std::string CurrentProofKey(const VaultKey& key);

/** @brief Wraps a key as the vaults of the earlier form did; for tests. */
std::string LegacyWrap(const VaultKey& key, std::string_view passphrase,
                       std::string_view salt, KdfCost cost);
/** @brief Seals as earlier versions did, without a number; for tests. */
std::string LegacySeal(const VaultKey& key, std::string_view object_id,
                       std::string_view plaintext);

}  // namespace mandua::sync
