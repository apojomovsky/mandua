#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace mandua::gui {

/** @brief The icon of the app among those of the desktop, for when its window
 * is closed.
 *
 * On Linux it speaks the protocol of KDE, StatusNotifierItem, which GNOME
 * understands with an extension that some distributions include. Where nothing
 * shows such icons it does nothing, and it appears if something does later.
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

#ifdef __WXMSW__
/** @brief Hears when the app is started again with the same notes. On Linux,
 * what reminds does it.
 */
class Listener {
 public:
  /** @brief Shows the window.
   * Its text is the tag of the reminder to show there; may be empty.
   */
  using Open = std::function<void(const std::string&)>;

  /** @brief Begins to listen.
   * @param root The notes that are open.
   * @param open Called on the thread of this, while the other one waits.
   */
  Listener(const std::filesystem::path& root, Open open);
  ~Listener();
  Listener(const Listener&) = delete;
  Listener& operator=(const Listener&) = delete;

 private:
  const Open open_;
  // One of Windows, that is never seen.
  void* window_ = nullptr;
};
#endif

/** @brief Keeps some notes for one app, until destroyed or the program ends. */
class Claim {
 public:
  /** @brief Claims some notes.
   * @param root Their folder.
   * @return Nothing if another app has them.
   */
  [[nodiscard]] static std::unique_ptr<Claim> Take(
      const std::filesystem::path& root);
  ~Claim();
  Claim(const Claim&) = delete;
  Claim& operator=(const Claim&) = delete;

 private:
  explicit Claim(std::intptr_t held) : held_(held) {}

  // What the system gives for it.
  const std::intptr_t held_;
};

/** @brief Tells whether something shows the icon of the app.
 * @return False on a desktop without a place for such icons.
 */
[[nodiscard]] bool ShowsTray();

/** @brief Shows the window of the app if it is running already with some notes,
 * perhaps with its window closed.
 * @param root Its notes.
 * @param tag Tag of the reminder to show there; may be empty.
 * @return False if it is not running.
 */
[[nodiscard]] bool ShowOpenApp(const std::filesystem::path& root,
                               const std::string& tag);

}  // namespace mandua::gui
