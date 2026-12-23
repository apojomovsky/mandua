#include "mandua/scroll_motion.h"

#include <algorithm>

namespace mandua {

double ScrollMotion::At(double now) const {
  if (Done(now)) return to_;
  const double left = 1 - std::max(now - start_, 0.0) / kDuration;
  return to_ - (to_ - from_) * left * left * left;
}

}  // namespace mandua
