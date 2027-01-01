#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "mandua/language.h"
#include "mandua/sync/connection.h"
#include "mandua/sync/remote.h"

namespace mandua::sync {

/** @brief Question of whether to use a relay; translated by Tr(). */
inline constexpr const char* kAwayQuestion =
    Mark("Also when you are away from home?");

/** @brief Gets what to know before answering kAwayQuestion.
 * @return Paragraphs, for the user.
 */
[[nodiscard]] std::vector<std::string> AwayExplanation();

/** @brief Gets the page that says how synchronizing away from home works.
 * @return Markdown, with a drawing.
 */
[[nodiscard]] std::string AwayPage();

/** @brief Gets the relays that anybody can use.
 * @return Addresses of those of the makers of iroh.
 */
[[nodiscard]] std::vector<std::string> PublicRelays();

/** @brief Reads the address of a relay that somebody typed.
 * @param typed Address; `https://` may be missing, and `?token=` may follow.
 * @return Whole address.
 * @throws std::invalid_argument if it cannot be one.
 */
[[nodiscard]] std::string ReadRelay(std::string_view typed);

/** @brief Gets what was chosen, in a few words.
 * @param away What the server told.
 * @return Text for the user.
 */
[[nodiscard]] std::string AwayLabel(const Away& away);

/** @brief Tells whether somebody has to be asked kAwayQuestion.
 * @param root Notes directory.
 * @return True if its server can be found away from home, and nobody has
 * answered on any device.
 */
[[nodiscard]] bool AsksAboutAway(const std::filesystem::path& root);

/** @brief Answers for all devices.
 * @param root Notes directory, connected to a server.
 * @param relays Relays to use; none to synchronize only at home.
 * @throws std::runtime_error if the server cannot be used.
 */
void ChooseAway(const std::filesystem::path& root,
                const std::vector<std::string>& relays);

/** @brief Where changing what was chosen is. */
struct AwayState {
  /** @brief Whether the server is being told. */
  bool busy = false;
  /** @brief Whether there is something to choose. */
  bool possible = false;
  /** @brief What is in use. */
  Away away;
  /** @brief Why it could not be changed, for the user; may be empty. */
  std::string error;
};

/** @brief Changes what was chosen, for an interface that must not wait.
 *
 * The server is contacted on another thread. What is asked for while busy is
 * ignored.
 */
class AwayChoice {
 public:
  /** @brief Starts with what is known.
   * @param root Notes directory.
   * @param changed Told, on another thread, that there is an answer; may be
   * empty.
   */
  explicit AwayChoice(std::filesystem::path root,
                      std::function<void()> changed = {});

  /** @brief Abandons what is running. */
  ~AwayChoice();

  AwayChoice(const AwayChoice&) = delete;
  AwayChoice& operator=(const AwayChoice&) = delete;

  /** @brief Gets what to show.
   * @return Copy of the state.
   */
  [[nodiscard]] AwayState State() const;

  /** @brief Answers for all devices.
   * @param relays Relays to use; none to synchronize only at home.
   */
  void Choose(std::vector<std::string> relays);

  /** @brief Uses a relay of the user for all devices, once it is seen that it
   * lets this one in. It takes some seconds, and State says what is wrong.
   * @param typed Its address, as ReadRelay takes it.
   */
  void UseOwn(std::string_view typed);

 private:
  void Start(std::vector<std::string> relays, bool check);

  const std::filesystem::path root_;
  const std::function<void()> changed_;
  mutable std::mutex mutex_;
  AwayState state_;
  // Shared with the thread that uses it; under the mutex.
  std::shared_ptr<Remote> remote_;
  std::atomic<bool> leaving_ = false;
  std::thread worker_;
};

}  // namespace mandua::sync
