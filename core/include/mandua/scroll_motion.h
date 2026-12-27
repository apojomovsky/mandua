#pragma once

#include <utility>
#include <vector>

namespace mandua {

/** @brief Glides from one position to another, slowing down. */
class ScrollMotion {
 public:
  /** @brief How long scrolling glides, in milliseconds. */
  static constexpr double kDuration = 125;
  /** @brief How long tabs and panes do, which are followed with the eyes. */
  static constexpr double kLonger = 180;

  /** @brief Starts a glide, replacing the one under way.
   * @param from Position now, in pixels.
   * @param to Position to end at.
   * @param now Time in milliseconds.
   * @param duration How long it takes.
   */
  void Start(double from, double to, double now, double duration = kDuration) {
    from_ = from;
    to_ = to;
    start_ = now;
    duration_ = duration;
  }

  /** @brief Gets where the glide ends.
   * @return Position in pixels.
   */
  [[nodiscard]] double Target() const { return to_; }

  /** @brief Gets the position at a time.
   * @param now Time in milliseconds.
   * @return Position in pixels, exactly the target once the glide is over.
   */
  [[nodiscard]] double At(double now) const;

  /** @brief Tells whether the glide is over.
   * @param now Time in milliseconds.
   * @return True from the end on.
   */
  [[nodiscard]] bool Done(double now) const {
    return now - start_ >= duration_;
  }

 private:
  double from_ = 0;
  double to_ = 0;
  double start_ = 0;
  double duration_ = kDuration;
};

/** @brief Finds the same place in something laid out in another way.
 * @param at Position in the first layout.
 * @param pairs Positions of the same things in both, rising.
 * @return Position in the second layout, in proportion between two things.
 */
[[nodiscard]] int Translate(int at,
                            const std::vector<std::pair<int, int>>& pairs);

}  // namespace mandua
