#include "mandua/scroll_motion.h"

#include <algorithm>
#include <cmath>

namespace mandua {

double ScrollMotion::At(double now) const {
  if (Done(now)) return to_;
  const double left = 1 - std::max(now - start_, 0.0) / kDuration;
  return to_ - (to_ - from_) * left * left * left;
}

int Translate(int at, const std::vector<std::pair<int, int>>& pairs) {
  std::pair<int, int> before{0, 0};
  for (const auto& pair : pairs) {
    if (pair.first > at) {
      return before.second +
             static_cast<int>(std::lround(
                 static_cast<double>(at - before.first) *
                 (pair.second - before.second) / (pair.first - before.first)));
    }
    before = pair;
  }
  return before.second + at - before.first;
}

}  // namespace mandua
