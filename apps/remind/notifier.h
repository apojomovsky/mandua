#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#include "mandua/workspace.h"

namespace mandua::remind {

/** @brief Who tells about the tasks of some notes. */
enum class Role {
  /** @brief An app that is open, which leaves it to the other one. */
  kApp,
  /** @brief The program with no window. */
  kBackground,
};

/** @brief What the one that reminds needs from its program. */
struct Handlers {
  /** @brief Writes what is being edited; false if it could not. Optional. */
  std::function<bool()> save = {};
  /** @brief A note was changed. Optional. */
  std::function<void()> changed = {};
  /** @brief Shows the task of a notification, or what is due if Reminders does
   * not find it, or only the window if `tag` is empty. `token` lets it come to
   * the front; possibly empty. */
  std::function<void(const std::string& tag, const std::string& token)> open =
      {};
  /** @brief Another one took its place. Optional. */
  std::function<void()> replaced = {};
};

/** @brief Shows a notification when a task is due, through D-Bus or as Windows
 * does.
 *
 * It lives in the main loop of the program, looks at the notes when they change
 * and sleeps until the next reminder. Of all that watch the same notes only one
 * tells, the one in the background if there is. On Windows there is only the
 * app.
 */
class Notifier {
 public:
  /** @brief Begins once the main loop runs.
   * @param workspace The notes; must outlive this.
   * @param role Which program this is.
   * @param handlers What it does in that program.
   */
  Notifier(Workspace& workspace, Role role, Handlers handlers);
  ~Notifier();
  Notifier(const Notifier&) = delete;
  Notifier& operator=(const Notifier&) = delete;

  /** @brief Looks again, as when the settings changed. */
  void Check();

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

/** @brief Takes the place of the one in the background, which ends it.
 * @param root Its notes.
 */
void StopBackground(const std::filesystem::path& root);

/** @brief Asks the app that is open to show the task of a notification.
 * @param root Its notes.
 * @param tag Tag of the notification; empty to show only the window.
 * @param token What lets its window come to the front; possibly empty.
 * @return False if none is open.
 */
[[nodiscard]] bool OpenInApp(const std::filesystem::path& root,
                             const std::string& tag, const std::string& token);

}  // namespace mandua::remind
