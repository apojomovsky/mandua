#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "sync/self.h"

namespace mandua::sync {

/** @brief A device that somebody with the passphrase let in. */
struct Membership {
  /** @brief Its identifier. */
  std::string id;
  /** @brief Its public key. */
  std::string public_key;
  /** @brief Public half of what opens the keys that are sealed to it; empty in
   * one of version 0.1.1. */
  std::string receiving;
  /** @brief Hash of the secret that it presents to the server. */
  std::string credential;
};

/** @brief Gets the key that lets devices in. No device keeps it: it comes from
 * what the passphrase opens, and is there only while connecting.
 * @param lock_secret Secret half of the lock.
 * @return Keys; the public half is known to every device and the server.
 */
Self JoiningKey(std::string_view lock_secret);

/** @brief Lets a device in.
 * @param joining Joining key.
 * @param vault_id Vault it is for.
 * @param member The device.
 * @param credential Secret that it will present.
 * @return Signed membership.
 */
std::string MakeMembership(const Self& joining, std::string_view vault_id,
                           const Self& member, std::string_view credential);

/** @brief Lets in a device that is elsewhere, from what it says of itself.
 * @param joining Joining key.
 * @param vault_id Vault it is for.
 * @param member Its public keys and the hash of its credential.
 * @return Signed membership.
 */
std::string MakeMembership(const Self& joining, std::string_view vault_id,
                           const Membership& member);

/** @brief Reads a membership, if it is good.
 * @param joining Public half of the joining key.
 * @param vault_id Vault it has to be for.
 * @param text Signed membership.
 * @return Nothing if it is anything else.
 */
std::optional<Membership> ReadMembership(std::string_view joining,
                                         std::string_view vault_id,
                                         std::string_view text);

}  // namespace mandua::sync
