#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "mandua/sync/vault.h"

#include "sync/crypto.h"
#include "sync/state.h"

namespace mandua::sync {

/** @brief The identity of this device in a vault. */
struct Self {
  /** @brief Identifier, made from the public key. */
  std::string id;
  /** @brief Ed25519 public key. */
  std::string public_key;
  /** @brief Ed25519 secret key. */
  std::string secret_key;
};

/** @brief Gets the identifier of a device.
 * @param public_key Its public key.
 * @return Identifier in hexadecimal.
 */
std::string IdOf(std::string_view public_key);

/** @brief Makes an identity.
 * @param seed Secret bytes that it always comes from.
 * @return Identity.
 * @throws std::runtime_error if the seed has another size.
 */
Self FromSeed(const std::string& seed);

/** @brief Gets what opens the keys that are sealed to a device.
 * @param self Device, with its secret key.
 * @return Receiver, always the same.
 */
Receiver ReceiverOf(const Self& self);

/** @brief Gets the identity of a folder.
 * @param state Record of the folder.
 * @param vault_id Vault it is for.
 * @return Nothing if it has none there, as when it was copied from another
 * computer.
 */
std::optional<Self> FindSelf(const State& state, std::string_view vault_id);

/** @brief Gives a folder an identity, in place of the one it had.
 * @param state Record of the folder.
 * @param vault_id Vault it is for.
 * @param seed Secret bytes that it comes from.
 */
void KeepSelf(State& state, std::string_view vault_id, const std::string& seed);

/** @brief Gives a folder a new identity, and forgets the one it had.
 * @param state Record of the folder.
 * @param vault_id Vault it is for.
 * @return Identity.
 */
Self MakeSelf(State& state, std::string_view vault_id);

/** @brief Signs a text.
 * @param self Who signs.
 * @param text What is signed.
 * @return Signature.
 */
std::string Sign(const Self& self, std::string_view text);

/** @brief Checks a signature.
 * @param public_key Key of who signed.
 * @param text What was signed.
 * @param signature Signature.
 * @return Whether it is good.
 */
bool IsSigned(std::string_view public_key, std::string_view text,
              std::string_view signature);

}  // namespace mandua::sync
