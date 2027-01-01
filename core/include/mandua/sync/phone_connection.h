#pragma once

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "mandua/sync/setup.h"
#include "mandua/sync/vault.h"

namespace mandua::sync {

/** @brief What connecting a phone is waiting for, on the computer. */
enum class PhoneStep {
  /** @brief A new passphrase, as nothing is connected yet. */
  kCreate,
  /** @brief A confirmation that the recovery key was saved. */
  kRecovery,
  /** @brief The passphrase of before. */
  kUnlock,
  /** @brief The phone, which has to get the code. */
  kCode,
  /** @brief The number that the phone shows. */
  kNumber,
  /** @brief Nothing; the phone is connected. */
  kDone,
};

/** @brief Where connecting a phone is. */
struct PhoneState {
  /** @brief Current step. */
  PhoneStep step = PhoneStep::kCreate;
  /** @brief Whether something runs that has to be waited for. */
  bool busy = false;
  /** @brief Whether it can be abandoned now without losing anything. */
  bool may_leave = true;
  /** @brief Why the last attempt failed, and what to try; may be empty. */
  std::string error;
  /** @brief Recovery key to show; only in kRecovery. */
  std::string recovery_key;
  /** @brief Whether this folder is connected, and can be synchronized. */
  bool configured = false;
  /** @brief Link for a QR code; empty if there is no code now. */
  std::string link;
  /** @brief The same code, to be typed. */
  std::string code;
  /** @brief Whether the code is being typed, so that it does not change. */
  bool typing = false;
  /** @brief Name that the phone gives itself; from kNumber on. */
  std::string phone;
  /** @brief What is being connected. */
  Kind kind = Kind::kPhone;
};

/** @brief Gets what to tell the user, the same in every interface.
 * @param state Where it is.
 * @return Heading and explanation.
 */
[[nodiscard]] StepText TextOf(const PhoneState& state);

/** @brief How long codes serve. */
struct PhoneTiming {
  /** @brief One that is scanned. */
  std::chrono::milliseconds scanned = std::chrono::minutes(2);
  /** @brief One that is typed, and how long those that are scanned follow each
   * other. */
  std::chrono::milliseconds whole = std::chrono::minutes(10);
  /** @brief How long a phone that was let in has to take what it needs. */
  std::chrono::milliseconds taking = std::chrono::seconds(20);
};

/** @brief Takes a computer through connecting a phone, or another computer,
 * that is beside it. If the
 * computer has no always-on device, it begins to serve its notes itself.
 *
 * All is done on another thread, so no method waits. One that does not suit the
 * current step, or comes while busy, does nothing.
 */
class PhoneConnection {
 public:
  /** @brief Starts with the passphrase.
   * @param root Notes directory.
   * @param changed Told, on another thread, that the state is another; may be
   * empty.
   * @param cost Cost of deriving a key from a new passphrase.
   * @param timing How long codes serve.
   * @param anew Whether to begin again from this computer, as when no other
   * device works. What it was connected to stays until the new passphrase is
   * given, and is not erased.
   * @param kind What is connected. The code for a computer is always typed.
   */
  explicit PhoneConnection(std::filesystem::path root,
                           std::function<void()> changed = {},
                           KdfCost cost = {}, PhoneTiming timing = {},
                           bool anew = false, Kind kind = Kind::kPhone);

  /** @brief Ends. A phone that was not let in is not, and what came from the
   * passphrase is forgotten. */
  ~PhoneConnection();

  PhoneConnection(const PhoneConnection&) = delete;
  PhoneConnection& operator=(const PhoneConnection&) = delete;

  /** @brief Gets where it is.
   * @return Copy of the state.
   */
  [[nodiscard]] PhoneState State() const;

  /** @brief Chooses the passphrase.
   * @param passphrase Passphrase.
   */
  void Create(std::string passphrase);

  /** @brief Confirms that the recovery key was saved. */
  void ConfirmSaved();

  /** @brief Takes the passphrase of before.
   * @param secret Passphrase or recovery key.
   */
  void Unlock(std::string secret);

  /** @brief Makes another code, as when there is none any more.
   * @param typing Whether it is to be typed, and not scanned.
   */
  void Renew(bool typing);

  /** @brief Takes the number that the phone shows.
   * @param number What was typed.
   */
  void Enter(std::string number);

 private:
  struct Work;
  void Run(PhoneStep step, bool may_leave,
           std::function<void(PhoneState&)> task);
  void Loop();
  bool Look(PhoneState& next);
  void Offer(PhoneState& next);
  void Fail(std::string reason);

  const std::filesystem::path root_;
  const std::function<void()> changed_;
  const KdfCost cost_;
  const PhoneTiming timing_;
  const bool anew_;
  // Only for the worker.
  std::unique_ptr<Work> work_;
  mutable std::mutex mutex_;
  std::condition_variable wake_;
  PhoneState state_;
  std::function<void(PhoneState&)> task_;
  // The step that it is for.
  PhoneStep asked_ = PhoneStep::kCreate;
  bool leaving_ = false;
  std::thread worker_;
};

}  // namespace mandua::sync
