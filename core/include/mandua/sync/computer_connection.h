#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

#include "mandua/sync/setup.h"

namespace mandua::sync {

/** @brief What connecting to a computer that is beside this device needs next.
 */
enum class ComputerStep {
  /** @brief The code that the computer shows. */
  kCode,
  /** @brief A yes to connecting to the computer of the code. */
  kConfirm,
  /** @brief A yes to sending the notes of this device there; only if it has
   * any.
   */
  kSend,
  /** @brief Nothing here; the number is typed on the computer. */
  kNumber,
  /** @brief Nothing; this device is connected. */
  kDone,
  /** @brief A yes to leaving the devices that it is connected to, for those of
   * the computer of the code. */
  kTaken,
};

/** @brief Where connecting to a computer is. */
struct ComputerState {
  /** @brief Current step. */
  ComputerStep step = ComputerStep::kCode;
  /** @brief Whether something runs that has to be waited for. In kNumber it
   * does, and can be abandoned. */
  bool busy = false;
  /** @brief Why the last attempt failed, and what to try; may be empty. */
  std::string error;
  /** @brief Address of the computer; from kConfirm on. */
  std::string address;
  /** @brief Four digits to show; only in kNumber. */
  std::string number;
  /** @brief Whether this folder is connected, and can be synchronized. */
  bool configured = false;
  /** @brief Whether it was connected, and has to be again. */
  bool again = false;
  /** @brief What this device is. */
  Kind kind = Kind::kPhone;
};

/** @brief Gets what to tell the user, the same in every interface.
 * @param state Where it is.
 * @return Heading and explanation.
 */
[[nodiscard]] StepText TextOf(const ComputerState& state);

/** @brief Takes a phone, or another computer, through connecting to a computer
 * that is beside it, the other side of PhoneConnection.
 *
 * What waits is done on another thread, so only the destructor may take some
 * seconds. A method that does not suit the current step does nothing.
 */
class ComputerConnection {
 public:
  /** @brief Starts with the code.
   * @param root Notes directory.
   * @param changed Told, on another thread, that the state is another; may be
   * empty.
   * @param itself Whether a code of this same device is taken, for the tests.
   * @param kind What this device is. On a computer the code is typed by whoever
   * sees it, so it is not asked whose computer it is.
   */
  explicit ComputerConnection(std::filesystem::path root,
                              std::function<void()> changed = {},
                              bool itself = false, Kind kind = Kind::kPhone);

  /** @brief Gives up, if it is not connected. */
  ~ComputerConnection();

  ComputerConnection(const ComputerConnection&) = delete;
  ComputerConnection& operator=(const ComputerConnection&) = delete;

  /** @brief Gets where it is.
   * @return Copy of the state.
   */
  [[nodiscard]] ComputerState State() const;

  /** @brief Takes the code. It connects nothing yet.
   * @param text What was typed, or the link that was scanned.
   */
  void Take(std::string_view text);

  /** @brief Agrees to what is asked: that it is the computer of the user, and
   * then that the notes go there.
   * @param name Name of this device, to be shown there.
   */
  void Confirm(std::string name);

  /** @brief Goes back to the step before, from a question. */
  void Return();

 private:
  struct Visit;
  void Connect(const std::string& name);
  void Restart();
  void Tell(const std::function<void(ComputerState&)>& change);

  const std::filesystem::path root_;
  const std::function<void()> changed_;
  const bool itself_;
  mutable std::mutex mutex_;
  ComputerState state_;
  bool leaving_ = false;
  std::unique_ptr<Visit> visit_;
  std::thread worker_;
};

}  // namespace mandua::sync
