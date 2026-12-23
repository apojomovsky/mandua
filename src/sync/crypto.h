#pragma once

#include <cstddef>
#include <string>
#include <string_view>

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

}  // namespace mandua::sync
