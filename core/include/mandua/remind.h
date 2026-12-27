#pragma once

#include <chrono>
#include <string>
#include <string_view>
#include <vector>

namespace mandua {

/** @brief One time when a task reminds. */
struct Remind {
  /** @brief What it counts from. */
  enum class Kind {
    /** @brief Some time before the task is due, or just then; that needs a
     * time. */
    kBefore,
    /** @brief At a time of that day. */
    kAt,
    /** @brief Never. */
    kNever,
  };

  /** @brief What it counts from. */
  Kind kind = Kind::kNever;
  /** @brief How long before, or the time since midnight. */
  std::chrono::minutes amount{0};

  /** @brief Compares two of them.
   * @param other The other one.
   * @return True if they are the same.
   */
  bool operator==(const Remind& other) const = default;
};

/** @brief When a task reminds. None is the usual way: at its time, or not at
 * all without one. A single one of the kind kNever is never. */
using Reminds = std::vector<Remind>;

/** @brief Puts them in order, each of them once.
 * @param reminds When to remind.
 * @return The same ones, from the task backwards and then by the clock.
 */
[[nodiscard]] Reminds Ordered(Reminds reminds);

/** @brief Reads a word such as `remind:10m`, `remind:0m,1h`, `remind:09:00` or
 * `remind:no`.
 * @param word The whole word.
 * @return What it says, or none if it is something else.
 */
[[nodiscard]] Reminds ReadReminds(std::string_view word);

/** @brief Writes them as ReadReminds takes them.
 * @param reminds When to remind; not the usual way.
 * @return The word.
 */
[[nodiscard]] std::string WriteReminds(const Reminds& reminds);

/** @brief Names them for people, after the name of a date.
 * @param reminds When to remind; not the usual way.
 * @return Such as `reminds 1 hour before`, `2 reminders` or `no reminder`.
 */
[[nodiscard]] std::string RemindName(const Reminds& reminds);

/** @brief Names how long before, or at what time, in few letters.
 * @param remind When to remind.
 * @return Such as `At the time`, `1 hour`, `At 09:00` or `No`.
 */
[[nodiscard]] std::string ShortRemind(const Remind& remind);

}  // namespace mandua
