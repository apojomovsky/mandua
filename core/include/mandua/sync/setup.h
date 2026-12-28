#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

#include "mandua/language.h"
#include "mandua/sync/sync.h"

namespace mandua::sync {

/** @brief What setting up a folder is waiting for. */
enum class SetupStep {
  /** @brief The server: a connection code, or address and token. */
  kServer,
  /** @brief The passphrase or recovery key of the server's vault. */
  kUnlock,
  /** @brief A passphrase for a server that has no vault. */
  kCreate,
  /** @brief A confirmation that the recovery key was saved. */
  kRecovery,
  /** @brief Nothing; the folder can be synchronized. */
  kDone,
};

/** @brief Where setting up a folder is. */
struct SetupState {
  /** @brief Current step. */
  SetupStep step = SetupStep::kServer;
  /** @brief Whether the server is being contacted. */
  bool busy = false;
  /** @brief Whether it can be abandoned now without losing anything. */
  bool may_leave = true;
  /** @brief Why the last attempt failed, and what to try; may be empty. */
  std::string error;
  /** @brief Whether files of this folder and of the server will be combined. */
  bool combines = false;
  /** @brief Recovery key to show; only in kRecovery. */
  std::string recovery_key;
  /** @brief Whether the folder was configured. */
  bool configured = false;
};

/** @brief What to tell the user in a step. */
struct StepText {
  /** @brief Heading. */
  std::string title;
  /** @brief What is asked for, and why. */
  std::string explanation;
};

/** @brief Gets what to tell the user, the same in every interface.
 * @param state Where setting up is.
 * @return Heading and explanation.
 */
[[nodiscard]] StepText TextOf(const SetupState& state);

/** @brief What to do with the code of DeviceCode(); translated by Tr(). */
inline constexpr const char* kDeviceHelp = Mark(
    "On the other device, open Connect an Always-On Device and paste this "
    "code, then enter your passphrase. Treat it like a password: send it only "
    "through something you trust.");

/** @brief Takes a folder through being connected to a server.
 *
 * The server is contacted on another thread, so no method waits for it. One
 * that does not suit the current step, or comes while busy, does nothing.
 */
class Setup {
 public:
  /** @brief Starts at the first step.
   * @param root Notes directory.
   * @param changed Told, on another thread, that work finished; may be empty.
   * @param cost Cost of deriving a key from a new passphrase.
   */
  explicit Setup(std::filesystem::path root, std::function<void()> changed = {},
                 KdfCost cost = {});

  /** @brief Abandons what is running, except for creating a vault. */
  ~Setup();

  Setup(const Setup&) = delete;
  Setup& operator=(const Setup&) = delete;

  /** @brief Gets where it is.
   * @return Copy of the state.
   */
  [[nodiscard]] SetupState State() const;

  /** @brief Contacts the server of a connection code.
   * @param code What the user gave.
   */
  void Join(std::string_view code);

  /** @brief Contacts a server given by its address.
   * @param server Address and token.
   */
  void Connect(const ServerAccess& server);

  /** @brief Unlocks the vault of the server.
   * @param secret Passphrase or recovery key.
   */
  void Unlock(std::string secret);

  /** @brief Creates the vault of the server.
   * @param passphrase Passphrase.
   * @param repeated The same, to catch mistakes.
   */
  void Create(std::string passphrase, std::string_view repeated);

  /** @brief Confirms that the recovery key was saved. */
  void ConfirmSaved();

 private:
  void Start(ServerAccess server);
  void Run(std::function<void(SetupState&)> work, bool may_leave = true);
  void Fail(std::string reason);
  void Save(const VaultKey& key);
  bool At(SetupStep step) const;

  const std::filesystem::path root_;
  const std::function<void()> changed_;
  const KdfCost cost_;
  // These two belong to the worker while busy.
  DeviceConfig config_;
  std::unique_ptr<Remote> remote_;
  mutable std::mutex mutex_;
  SetupState state_;
  std::thread worker_;
};

/** @brief Gets the code that connects another device to the same server.
 * @param root Notes directory.
 * @return Code, as secret as a password.
 * @throws std::runtime_error if the folder is not set up, or was set up
 * without a code; the message says what to do.
 */
[[nodiscard]] std::string DeviceCode(const std::filesystem::path& root);

/** @brief Tells whether to offer connecting a folder just opened.
 * @param root Notes directory.
 * @return True if it has no files, is not set up, and the user did not choose
 * to start fresh.
 */
[[nodiscard]] bool OffersSetup(const std::filesystem::path& root);

}  // namespace mandua::sync
