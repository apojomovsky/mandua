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
#include "mandua/sync/joiner.h"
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
  /** @brief Whether to synchronize away from home too, which is asked once. */
  kAway,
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
  /** @brief Whether the folder was connected already, with a version that did
   * not keep all that this one needs. */
  bool again = false;
  /** @brief Whether another device removed this one. */
  bool removed = false;
  /** @brief Whether the server did not know this one the last time. */
  bool forgotten = false;
  /** @brief Whether Return() leads back to the code. */
  bool may_return = false;
  /** @brief Recovery key to show; only in kRecovery. */
  std::string recovery_key;
  /** @brief Whether the folder was configured. */
  bool configured = false;
};

/** @brief What to tell the user in a step. */
struct StepText {
  /** @brief Heading. */
  std::string title;
  /** @brief What is asked for, and why; blank lines between paragraphs. */
  std::string explanation;
};

/** @brief Gets what to tell the user, the same in every interface.
 * @param state Where setting up is.
 * @return Heading and explanation.
 */
[[nodiscard]] StepText TextOf(const SetupState& state);

/** @brief What is asked before connecting anything; translated by Tr(). */
inline constexpr const char* kStartTitle =
    Mark("Have your notes on all your devices");

/** @brief What it means, below; translated by Tr(). */
inline constexpr const char* kStartHelp =
    Mark("No account. Everything is encrypted, and nothing is deleted.");

/** @brief What is asked before connecting two computers; translated by Tr(). */
inline constexpr const char* kWhichTitle =
    Mark("Which computer has your notes?");

/** @brief What to answer if both have them; translated by Tr(). */
inline constexpr const char* kWhichHelp =
    Mark("If both do, choose the one that your phone is connected to.");

/** @brief What is asked before beginning again; translated by Tr(). */
inline constexpr const char* kAnewTitle =
    Mark("Begin again from this computer?");

/** @brief What beginning again does; translated by Tr(). */
inline constexpr const char* kAnewHelp = Mark(
    "Its notes stay. Then you add your other devices again, and the notes of "
    "all are combined. Nothing is deleted.");

/** @brief What is being connected, which the texts name. */
enum class Kind {
  /** @brief A phone or a tablet. */
  kPhone,
  /** @brief Another computer. */
  kComputer,
};

/** @brief Tells whether a text is the whole code that a computer shows for a
 * device beside it, which is typed or scanned.
 * @param text What was typed or pasted.
 * @return True if it is, used or not.
 */
[[nodiscard]] bool IsShortCode(std::string_view text);

/** @brief What to do with the code of DeviceCode(); translated by Tr(). */
inline constexpr const char* kDeviceHelp = Mark(
    "On the other computer, open Mandu'a, choose Devices, I Have a Code, and "
    "paste this one. Then it asks for your passphrase. The code connects one "
    "device and lasts a day. Treat it like a password: send it only through "
    "something you trust.");

/** @brief Takes a folder through being connected to a server.
 *
 * The server is contacted on another thread, so no method waits for it. One
 * that does not suit the current step, or comes while busy, does nothing.
 */
class Setup {
 public:
  /** @brief Starts at the first step, or at the passphrase if that is all that
   * is missing.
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
   * @param secret Passphrase or recovery key. A connection code is taken as
   * Join() does.
   */
  void Unlock(std::string secret);

  /** @brief Goes back from the passphrase to the server, as to give another
   * code. */
  void Return();

  /** @brief Creates the vault of the server.
   * @param passphrase Passphrase.
   */
  void Create(std::string passphrase);

  /** @brief Confirms that the recovery key was saved. */
  void ConfirmSaved();

  /** @brief Answers whether to synchronize away from home too.
   * @param relay Whether to use the public relays.
   */
  void Choose(bool relay);

 private:
  [[nodiscard]] SetupStep Last() const;
  void Start(const ServerAccess& server);
  void Run(std::function<void(SetupState&)> work, bool may_leave = true);
  void Fail(std::string reason);
  void Keep(SetupState& next, std::string recovery);
  bool At(SetupStep step) const;

  const std::filesystem::path root_;
  const std::function<void()> changed_;
  const KdfCost cost_;
  // These belong to the worker while busy.
  std::unique_ptr<Joiner> joiner_;
  bool by_code_ = false;
  int wrong_ = 0;
  mutable std::mutex mutex_;
  SetupState state_;
  std::thread worker_;
};

/** @brief Where making a code for another device is. */
struct InvitationState {
  /** @brief Whether the server is being asked. */
  bool busy = true;
  /** @brief The code; empty until there is one. */
  std::string code;
  /** @brief Why there is none, for the user; may be empty. */
  std::string error;
};

/** @brief Makes a code for another device, for an interface that must not wait.
 *
 * The server is contacted on another thread.
 */
class Invitation {
 public:
  /** @brief Asks for a code.
   * @param root Notes directory.
   * @param changed Told, on another thread, that there is an answer; may be
   * empty.
   */
  explicit Invitation(std::filesystem::path root,
                      std::function<void()> changed = {});

  /** @brief Waits for what is running. */
  ~Invitation();

  Invitation(const Invitation&) = delete;
  Invitation& operator=(const Invitation&) = delete;

  /** @brief Gets where it is.
   * @return Copy of the state.
   */
  [[nodiscard]] InvitationState State() const;

 private:
  mutable std::mutex mutex_;
  InvitationState state_;
  std::thread worker_;
};

/** @brief Tells whether to offer connecting a folder just opened.
 * @param root Notes directory.
 * @return True if it has no files, is not set up, and the user did not choose
 * to start fresh.
 */
[[nodiscard]] bool OffersSetup(const std::filesystem::path& root);

}  // namespace mandua::sync
