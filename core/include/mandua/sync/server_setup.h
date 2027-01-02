#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "mandua/sync/setup.h"
#include "mandua/sync/vault.h"

namespace mandua::sync {

/** @brief What setting up an always-on device is waiting for. */
enum class ServerStep {
  /** @brief A new passphrase, as nothing is connected yet. */
  kCreate,
  /** @brief A confirmation that the recovery key was saved. */
  kRecovery,
  /** @brief The address, user and password of the other computer. */
  kPlace,
  /** @brief Nothing; it is being set up. Cancel() still works. */
  kWorking,
  /** @brief Nothing; the folder uses it. */
  kDone,
};

/** @brief How far it is, in kWorking. */
enum class ServerStage {
  /** @brief Entering the other computer and looking at it. */
  kLooking,
  /** @brief Copying the program and starting it. */
  kInstalling,
  /** @brief Sending the notes, encrypted. */
  kSending,
  /** @brief The other one has everything; the devices go to it. */
  kTelling,
};

/** @brief Why it failed, for a button that suits it. */
enum class ServerProblem {
  /** @brief It did not. */
  kNone,
  /** @brief Nothing answers at that address. */
  kNoAnswer,
  /** @brief The user or the password is wrong. */
  kNotLetIn,
  /** @brief Another computer answers there than the one of before. */
  kOtherKey,
  /** @brief Its processor, its system or the version of that do not serve. */
  kUnsuitable,
  /** @brief It keeps notes already, for which a code is needed. */
  kTaken,
  /** @brief It was started, but this computer cannot reach it. */
  kUnreachable,
  /** @brief These notes have an always-on device. Only at the beginning. */
  kHasOne,
  /** @brief Somebody cancelled. */
  kCancelled,
  /** @brief Anything else, as the error says. */
  kOther,
};

/** @brief What ServerSetup is for. */
enum class ServerPurpose {
  /** @brief Setting one up. */
  kSetUp,
  /** @brief Updating the one that the folder uses. */
  kUpdate,
};

/** @brief Where setting up an always-on device is. */
struct ServerSetupState {
  /** @brief Current step. */
  ServerStep step = ServerStep::kCreate;
  /** @brief Whether something runs that has to be waited for. */
  bool busy = false;
  /** @brief Whether it can be abandoned now without losing anything. False
   * while the recovery key was not confirmed. */
  bool may_leave = true;
  /** @brief Why the last attempt failed, and what to try; may be empty. */
  std::string error;
  /** @brief The same, for programs. */
  ServerProblem problem = ServerProblem::kNone;
  /** @brief Recovery key to show; only in kRecovery. */
  std::string recovery_key;
  /** @brief How far it is; only in kWorking. */
  ServerStage stage = ServerStage::kLooking;
  /** @brief Percentage of kSending that is done; empty if it is not known. */
  std::optional<int> percent;
  /** @brief The other computer, as it was typed. */
  std::string host;
  /** @brief User of before there, if it is known. */
  std::string user;
  /** @brief Whether the one that there is gets this version. */
  bool updating = false;
};

/** @brief Gets what to tell the user, the same in every interface.
 * @param state Where it is.
 * @return Heading and explanation.
 */
[[nodiscard]] StepText TextOf(const ServerSetupState& state);

/** @brief Gets what was done and what is being done, for kWorking.
 * @param state Where it is.
 * @return A line for each; the last one is not finished.
 */
[[nodiscard]] std::vector<std::string> LinesOf(const ServerSetupState& state);

/** @brief Gets the page that says what the other computer needs.
 * @return Markdown.
 */
[[nodiscard]] std::string ServerGuide();

/** @brief The other computer, as somebody types it. */
struct ServerPlace {
  /** @brief Name or IPv4 address; `:port` may follow if its SSH has another. */
  std::string host;
  /** @brief User there. */
  std::string user;
  /** @brief Password there. Empty to enter with the SSH keys of the user. */
  std::string password;
  /** @brief Whether the user says that its system was installed anew, so
   * another key than before is right. Only after kOtherKey. */
  bool anew = false;
};

/** @brief What tests replace. */
struct ServerSetupOptions {
  /** @brief Program that runs commands in the other computer. */
  std::string ssh = "ssh";
  /** @brief Folder with `mandua-server` and `lib/`; empty for that of the
   * installed program. */
  std::filesystem::path programs;
  /** @brief Port of the new server; 0 for the one that suits. */
  int port = 0;
  /** @brief Whether the other computer may be this one. */
  bool allow_here = false;
  /** @brief How long the new server has to answer. */
  std::chrono::milliseconds answering = std::chrono::seconds(15);
};

/** @brief Puts an always-on device in another computer, which needs only Linux
 * and SSH, and makes a folder use it.
 *
 * If this computer served the notes until now, the same server moves there,
 * with its data, its key and its port, and the other devices find it by
 * themselves. This computer stops serving only once the other one answered with
 * everything. Before that, a failure or Cancel leaves the folder as it was.
 *
 * All is done on another thread, so no method waits. One that does not suit the
 * current step, or comes while busy, does nothing.
 */
class ServerSetup {
 public:
  /** @brief Tells whether this installation can do it: on Linux, with the
   * program of the server beside this one.
   * @return Whether to offer it.
   */
  [[nodiscard]] static bool IsPossible();

  /** @brief Starts with a passphrase if nothing is connected, or else with the
   * other computer.
   * @param root Notes directory.
   * @param changed Told, on another thread, that the state is another; may be
   * empty.
   * @param cost Cost of deriving a key from a new passphrase.
   * @param options What tests replace.
   * @param purpose What it is for. To update it starts with the other computer.
   */
  explicit ServerSetup(std::filesystem::path root,
                       std::function<void()> changed = {}, KdfCost cost = {},
                       ServerSetupOptions options = {},
                       ServerPurpose purpose = ServerPurpose::kSetUp);

  /** @brief Ends. What runs is abandoned, which may leave in the other computer
   * a server that nobody uses and that the next try replaces: call Cancel and
   * wait until it is not busy to take that away too. */
  ~ServerSetup();

  ServerSetup(const ServerSetup&) = delete;
  ServerSetup& operator=(const ServerSetup&) = delete;

  /** @brief Gets where it is.
   * @return Copy of the state.
   */
  [[nodiscard]] ServerSetupState State() const;

  /** @brief Chooses the passphrase.
   * @param passphrase Passphrase, at least 8 bytes.
   */
  void Create(std::string passphrase);

  /** @brief Confirms that the recovery key was saved. */
  void ConfirmSaved();

  /** @brief Sets the other computer up, or updates it. Once it is done, whoever
   * synchronizes the folder should do it again soon: see AutoSync::Request.
   * @param place The other computer. Its password is forgotten when this ends.
   */
  void Install(ServerPlace place);

  /** @brief Gives up what runs. It goes back to kPlace, a moment later. Once
   * the other one has everything, it only ends the wait. */
  void Cancel();

 private:
  struct Work;
  void Loop();
  void Run(ServerStep step, ServerStep meanwhile, bool may_leave,
           std::function<void(ServerSetupState&)> task);
  void Tell(ServerStage stage, std::optional<int> percent = {});
  void Move(const ServerPlace& place);
  void Renew(const ServerPlace& place);
  [[nodiscard]] std::filesystem::path Programs() const;

  const std::filesystem::path root_;
  const std::function<void()> changed_;
  const KdfCost cost_;
  const ServerSetupOptions options_;
  // Only for the worker, except for what is being waited for.
  std::unique_ptr<Work> work_;
  std::atomic<bool> cancelled_ = false;
  mutable std::mutex mutex_;
  std::condition_variable wake_;
  ServerSetupState state_;
  std::function<void(ServerSetupState&)> task_;
  bool leaving_ = false;
  std::thread worker_;
};

}  // namespace mandua::sync
