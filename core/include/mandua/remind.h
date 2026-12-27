#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>

namespace mandua {

/** @brief When a task reminds, if not in the usual way: at its time, or not at
 * all without one. */
struct Remind {
  /** @brief What it counts from. */
  enum class Kind {
    /** @brief Some time before the task is due; that needs a time. */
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

/** @brief Reads a word such as `remind:10m`, `remind:09:00` or `remind:no`.
 * @param word The whole word.
 * @return What it says, or an empty optional if it is something else.
 */
[[nodiscard]] std::optional<Remind> ReadRemind(std::string_view word);

/** @brief Writes it as ReadRemind takes it.
 * @param remind When to remind.
 * @return The word.
 */
[[nodiscard]] std::string WriteRemind(const Remind& remind);

/** @brief Names it for people, after the name of a date.
 * @param remind When to remind.
 * @return Such as `reminds 1 hour before` or `no reminder`.
 */
[[nodiscard]] std::string RemindName(const Remind& remind);

/** @brief Names how long before, or at what time, in few letters.
 * @param remind When to remind.
 * @return Such as `1 hour`, `At 09:00` or `No`.
 */
[[nodiscard]] std::string ShortRemind(const Remind& remind);

}  // namespace mandua
