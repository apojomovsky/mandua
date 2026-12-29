#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "mandua/sync/remote.h"
#include "mandua/sync/sync.h"

namespace mandua::sync {

/** @brief Connects a folder to a server with an invitation, step by step.
 *
 * The invitation is used up by the first of Unlock, Create or Enter that
 * works, and the same object may repeat them after a failure. Nothing is kept
 * before Save. All of it waits for the server.
 */
class Joiner {
 public:
  /** @brief Prepares to connect a folder.
   * @param root Notes directory.
   * @param server What a code carries, or an address and the token of a server
   * without encryption.
   * @throws std::invalid_argument if the address is unusable or unsafe.
   */
  Joiner(std::filesystem::path root, ServerAccess server);

  /** @brief Gives up. */
  ~Joiner();

  Joiner(const Joiner&) = delete;
  Joiner& operator=(const Joiner&) = delete;

  /** @brief Tells whether the server has a vault, which then has to be
   * unlocked, or one has to be created.
   * @return Whether there is one.
   * @throws std::runtime_error if the server cannot be used.
   */
  [[nodiscard]] bool HasVault();

  /** @brief Enters without a passphrase, if this folder has all the keys, as
   * when only the address changed.
   * @return Whether it did.
   * @throws std::runtime_error if the server cannot be used.
   */
  [[nodiscard]] bool Enter();

  /** @brief Tells whether files of this folder and of the server will be
   * combined. Only for a vault that was unlocked.
   * @return Whether both have files.
   */
  [[nodiscard]] bool Combines();

  /** @brief Unlocks the vault and joins.
   * @param secret Passphrase or recovery key.
   * @param cost Cost of a new derivation, for a vault of the earlier form.
   * @return A new recovery key to show once, if the vault was of the earlier
   * form; empty otherwise.
   * @throws std::runtime_error if the secret is wrong or the server fails.
   */
  std::string Unlock(std::string_view secret, KdfCost cost = {});

  /** @brief Joins and creates the vault.
   * @param passphrase At least 8 bytes.
   * @param cost Cost of its derivation.
   * @return Recovery key to show once.
   * @throws std::invalid_argument if the passphrase is too short.
   * @throws std::runtime_error if there is a vault already or the server fails.
   */
  std::string Create(std::string_view passphrase, KdfCost cost = {});

  /** @brief Keeps the connection in the folder. After one of the others.
   * @throws std::runtime_error if it cannot be written.
   */
  void Save();

  /** @brief Makes what runs fail; callable from any thread. */
  void Cancel();

 private:
  void Join(std::string_view vault_id);

  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/** @brief Makes the code that connects one more device, within a day. Waits for
 * the server.
 * @param root Notes directory.
 * @return Code, as secret as a password.
 * @throws std::runtime_error if the folder is not set up, or was set up without
 * a code, or the server fails; the message says what to do.
 */
[[nodiscard]] std::string InviteDevice(const std::filesystem::path& root);

}  // namespace mandua::sync
