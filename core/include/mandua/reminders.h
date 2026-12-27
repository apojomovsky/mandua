#pragma once

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/dates.h"
#include "mandua/tasks.h"
#include "mandua/workspace.h"

namespace mandua {

/** @brief A notification to show. */
struct Reminder {
  /** @brief Names it among those of this device; a number. */
  std::string tag;
  /** @brief What to do. */
  std::string title;
  /** @brief When it is due, and its note; or which ones, if it is for many. */
  std::string body;
  /** @brief How many tasks it is about. Only that of one has buttons; the
   * others open *Today*. */
  std::size_t count = 1;
};

/** @brief What there is to do about reminders. */
struct ReminderCheck {
  /** @brief Notifications to show now. */
  std::vector<Reminder> show;
  /** @brief Tags of those to take away. */
  std::vector<std::string> remove;
  /** @brief When to check again, if nothing changes before. */
  std::optional<Instant> next;
};

/** @brief Tells once, on this device, when tasks are due.
 *
 * It keeps what it told next to the notes, in a file that is not synchronized.
 * Only one program may use it at a time.
 */
class Reminders {
 public:
  /** @brief How long after its time a reminder is still told. */
  static constexpr std::chrono::hours kLate{12};
  /** @brief How long *In an hour* waits. */
  static constexpr std::chrono::hours kLater{1};
  /** @brief How many are told one by one. */
  static constexpr std::size_t kOneByOne = 3;

  /** @brief Creates it for some notes. Nothing before the first check is told.
   * @param workspace The notes; must outlive this.
   */
  explicit Reminders(Workspace& workspace);

  /** @brief Finds what to tell, and takes it as told.
   * @param now This minute.
   * @return What to show, and until when to wait.
   * @throws std::runtime_error if the notes cannot be read or the file cannot
   * be written; nothing is taken as told then.
   */
  [[nodiscard]] ReminderCheck Check(Instant now);

  /** @brief Tells nothing more, as when the user turns them off.
   * What comes until the next check is not told either.
   * @return Tags of the notifications to take away.
   */
  [[nodiscard]] std::vector<std::string> Stop();

  /** @brief Ticks the task of a notification.
   * @param tag Its tag.
   * @param today The day of the device.
   * @return False if it is not as it was; nothing was written.
   * @throws std::runtime_error if the note cannot be read or written.
   */
  [[nodiscard]] bool Done(std::string_view tag, Day today);

  /** @brief Tells it again in an hour.
   * @param tag Its tag.
   * @param now This minute.
   */
  void Later(std::string_view tag, Instant now);

  /** @brief Finds the task of a notification, to go to it.
   * @param tag Its tag.
   * @return The task, whose line and source are known; or an empty optional if
   * it is about many or was forgotten.
   */
  [[nodiscard]] std::optional<DueTask> Find(std::string_view tag) const;

 private:
  // A task that was told, is shown or waits.
  struct One {
    std::string id;
    std::string source;
    std::size_t line = 0;
    // When it reminds.
    Instant at;
    // Of its notification.
    std::string tag = {};
    // When to tell it again.
    Instant until = {};
  };
  struct State {
    std::optional<Instant> since;
    unsigned last = 0;
    std::vector<One> told;
    std::vector<One> shown;
    std::vector<One> waiting;
  };

  [[nodiscard]] State Load() const;
  void Store(const State& state) const;

  Workspace& workspace_;
  std::filesystem::path file_;
};

}  // namespace mandua
