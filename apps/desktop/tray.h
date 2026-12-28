#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace mandua::gui {

/** @brief The icon of the app among those of the desktop, for when its window
 * is closed.
 *
 * It speaks the protocol of KDE, StatusNotifierItem, which GNOME understands
 * with an extension that some distributions include. Where nothing shows such
 * icons it does nothing, and it appears if something does later.
 */
class Tray {
 public:
  /** @brief What its menu does. */
  struct Handlers {
    /** @brief Shows the window. */
    std::function<void()> open;
    /** @brief Ends the app. */
    std::function<void()> quit;
  };

  /** @brief Puts the icon there.
   * @param handlers What its menu does; they may destroy this.
   * @param state How things are, a line of the menu.
   */
  Tray(Handlers handlers, const std::string& state);
  ~Tray();
  Tray(const Tray&) = delete;
  Tray& operator=(const Tray&) = delete;

  /** @brief Changes the line that tells how things are.
   * @param state The new one.
   */
  void Tell(const std::string& state);

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

/** @brief Shows the window of the app if it is running already with some notes,
 * perhaps with its window closed.
 * @param root Its notes.
 * @param tag Tag of the reminder to show there; may be empty.
 * @return False if it is not running.
 */
[[nodiscard]] bool ShowOpenApp(const std::filesystem::path& root,
                               const std::string& tag);

}  // namespace mandua::gui
