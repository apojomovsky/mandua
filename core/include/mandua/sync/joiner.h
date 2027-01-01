#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "mandua/sync/remote.h"
#include "mandua/sync/sync.h"
#include "mandua/sync/vault.h"

namespace mandua::sync {

/** @brief How a device enters that another one let in. */
struct Admission {
  /** @brief The unlocked vault, with the membership. */
  VaultKey key;
  /** @brief Seed of the identity that the membership is for. */
  std::string seed;
  /** @brief Credential that the membership is for. */
  std::string credential;
};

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

  /** @brief Unlocks the vault and joins. The invitation is used up only if the
   * secret is right.
   * @param secret Passphrase or recovery key.
   * @throws std::runtime_error if the secret is wrong or the server fails.
   */
  void Unlock(std::string_view secret);

  /** @brief Creates the vault and joins.
   * @param passphrase At least 8 bytes.
   * @param cost Cost of its derivation.
   * @return Recovery key to show once.
   * @throws std::invalid_argument if the passphrase is too short.
   * @throws std::runtime_error if there is a vault already or the server fails.
   */
  std::string Create(std::string_view passphrase, KdfCost cost = {});

  /** @brief Joins with what another device gave, which signed it with the
   * passphrase. The invitation is the one of the constructor.
   * @param admission What it gave, and the secrets made here for it.
   * @throws std::runtime_error if the server fails or removed that device.
   */
  void EnterWith(const Admission& admission);

  /** @brief Gets how this device reaches the server, once it joined.
   * @return Access with its own credential.
   */
  [[nodiscard]] ServerAccess Access() const;

  /** @brief Keeps the connection in the folder. After one of the others.
   * @throws std::runtime_error if it cannot be written.
   */
  void Save();

  /** @brief Makes what runs fail; callable from any thread. */
  void Cancel();

 private:
  bool Present(const std::string& membership, const std::string& credential);
  void KeepAccess();
  void LetIn();
  void Repair();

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

/** @brief Finds out if a folder was connected with a version before 0.1.1, and
 * needs its passphrase once to go on.
 * @param root Notes directory.
 * @return Access for a Joiner, with no new code; empty if it is not so.
 * @throws std::runtime_error if what the folder keeps cannot be read.
 */
std::optional<ServerAccess> NeedsPassphrase(const std::filesystem::path& root);

/** @brief Tells whether another device removed this one, as far as it knows.
 * @param root Notes directory.
 * @return False once it is connected again, or if what it keeps cannot be read.
 */
[[nodiscard]] bool WasRemoved(const std::filesystem::path& root);

/** @brief Tells whether the server did not know this device the last time, or
 * was another one, so that it has to be connected again.
 * @param root Notes directory.
 * @return False once it is connected again, or if what it keeps cannot be read.
 */
[[nodiscard]] bool WasForgotten(const std::filesystem::path& root);

/** @brief Tells whether a folder has to go through Setup before it can show or
 * add devices, as it was never connected, was removed or forgotten, or needs
 * its passphrase.
 * @param root Notes directory.
 * @return False also if what the folder keeps cannot be read, which whoever
 *   tries then tells.
 */
[[nodiscard]] bool MustConnect(const std::filesystem::path& root);

}  // namespace mandua::sync
