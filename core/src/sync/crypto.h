#pragma once

#include <cstddef>
#include <optional>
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
/** @brief Decodes what Hex() gives; throws if it is anything else. */
std::string Unhex(const std::string& hex);
/** @brief Returns the BLAKE2b hash of @p data, keyed when @p key is given. */
std::string Hash(std::string_view data, std::string_view key);
/** @brief Returns the key that proved a change of @p key in version 0.1.0. */
std::string ProofKey(const VaultKey& key);
/** @brief Returns the other one, which came from the last key of the contents.
 */
std::string CurrentProofKey(const VaultKey& key);

/** @brief Encrypts @p secret for the owner of @p public_key. */
std::string SealTo(std::string_view public_key, const std::string& secret);
/** @brief Reverses SealTo; empty if it is not a key for that owner. */
std::optional<std::string> OpenWith(std::string_view secret_key,
                                    std::string_view sealed);
/** @brief Encrypts @p plaintext with @p key, bound to @p associated. */
std::string Enclose(std::string_view key, std::string_view associated,
                    std::string_view plaintext);
/** @brief Reverses Enclose; empty if anything is another. */
std::optional<std::string> Disclose(std::string_view key,
                                    std::string_view associated,
                                    std::string_view sealed);
/** @brief Seals as earlier versions did, without a number; for tests. */
std::string LegacySeal(const VaultKey& key, std::string_view object_id,
                       std::string_view plaintext);

}  // namespace mandua::sync
