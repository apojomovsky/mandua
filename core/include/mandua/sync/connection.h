#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace mandua::sync {

/** @brief How the always-on device is found from other networks. */
struct Away {
  /** @brief What it is found by, which opens nothing; empty if it cannot. */
  std::string id;
  /** @brief Computers that introduce the devices to each other, by address.
   * With none they synchronize only at home. */
  std::vector<std::string> relays;
  /** @brief Whether somebody chose that, also if it was none. */
  bool chosen = false;

  /** @brief Compares all of it. */
  bool operator==(const Away&) const = default;
};

/** @brief What a device needs to use a server, besides unlocking the vault. */
struct ServerAccess {
  /** @brief Address: `https://host[:port][/prefix]`, or `http://`. */
  std::string url;
  /** @brief Credential of the device; an invitation in a code. */
  std::string token;
  /** @brief Whether unencrypted HTTP to other computers was accepted. */
  bool allow_http = false;
  /** @brief SHA-256 of the only public key accepted from the server, as bytes;
   * empty to require a certificate the system trusts. */
  std::string fingerprint = {};
  /** @brief Hash of the last change of key that whoever made the code knew;
   * empty if it was the server. */
  std::string last_change = {};
  /** @brief How to find it from other networks, as it said last. */
  Away away = {};
};

/** @brief Makes a secret that lets one device join, for Remote::Invite and a
 * code.
 * @return Random secret in hexadecimal.
 */
[[nodiscard]] std::string NewInvitation();

/** @brief Writes the code that gives a device access to a server. With relays
 * it also tells how to find it from other networks.
 * @param server Server with its own certificate.
 * @return Code starting with `mandua://`; as secret as a password.
 * @throws std::invalid_argument if the server cannot be told in a code: it
 * needs an `https://` address, a fingerprint and a token of its own making.
 */
[[nodiscard]] std::string ConnectionCode(const ServerAccess& server);

/** @brief Reads a connection code.
 * @param code Code, possibly between blanks.
 * @return Access to the server.
 * @throws std::invalid_argument if the code is not whole.
 */
[[nodiscard]] ServerAccess ParseConnectionCode(std::string_view code);

/** @brief Tells whether a text is meant as a connection code.
 * @param text Text to check.
 * @return True if it starts as one, whole or not.
 */
[[nodiscard]] bool LooksLikeCode(std::string_view text);

}  // namespace mandua::sync
