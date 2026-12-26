#pragma once

#include <string>

namespace mandua::sync {

/** @brief What tells a server apart and proves that a device may use it. */
struct Identity {
  /** @brief Secret that devices present, in hexadecimal. */
  std::string token;
  /** @brief Private key in DER. */
  std::string key;
  /** @brief Certificate for the key in DER, signed by itself. */
  std::string certificate;
};

/** @brief Makes the identity of a new server.
 * @return Random identity.
 * @throws std::runtime_error if the system fails to make one.
 */
[[nodiscard]] Identity NewIdentity();

/** @brief Gets what a connection code tells about a server's certificate.
 * @param identity Identity of the server.
 * @return SHA-256 of the public key, as bytes.
 * @throws std::runtime_error if the certificate is damaged.
 */
[[nodiscard]] std::string Fingerprint(const Identity& identity);

}  // namespace mandua::sync
