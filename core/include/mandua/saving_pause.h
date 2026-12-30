#pragma once

#include <algorithm>
#include <chrono>
#include <optional>

namespace mandua {

/** @brief When to save what is being typed: after a pause, or soon anyway.
 *
 * Somebody who writes without stopping would otherwise lose everything if the
 * app or the computer stopped.
 */
class SavingPause {
 public:
  /** @brief Tells the time that goes by. */
  using Clock = std::chrono::steady_clock;
  /** @brief The most that typing puts off saving, unless the pause is longer.
   */
  static constexpr int kLongestMilliseconds = 5000;

  /** @brief Something was typed.
   * @param pause Milliseconds without typing after which to save.
   * @param now The current time.
   * @return Milliseconds from now to save, instead of what was said before.
   */
  int Typed(int pause, Clock::time_point now = Clock::now()) {
    if (!since_) since_ = now;
    const auto gone =
        std::chrono::duration_cast<std::chrono::milliseconds>(now - *since_)
            .count();
    const auto left = std::max(pause, kLongestMilliseconds) - gone;
    return static_cast<int>(std::clamp<long long>(left, 1, pause));
  }

  /** @brief It was time to save, whether or not that worked. */
  void Passed() { since_.reset(); }

 private:
  // The first change since then.
  std::optional<Clock::time_point> since_;
};

}  // namespace mandua
