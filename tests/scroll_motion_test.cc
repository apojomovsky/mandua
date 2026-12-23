#include "mandua/scroll_motion.h"

#include <catch2/catch_test_macros.hpp>

using mandua::ScrollMotion;

TEST_CASE("a glide slows down and ends exactly where it should") {
  ScrollMotion motion;
  motion.Start(100, 20, 1000);
  // Frames may be stamped slightly before the wheel was turned.
  CHECK(motion.At(990) == 100);
  CHECK(motion.At(1000) == 100);
  double before = 100;
  double step = 1000;
  for (int frame = 1; frame <= 12; ++frame) {
    const double now = 1000 + frame * 10;
    const double at = motion.At(now);
    CHECK(at < before);
    CHECK(before - at < step);
    step = before - at;
    before = at;
    CHECK_FALSE(motion.Done(now));
  }
  CHECK(motion.At(1000 + ScrollMotion::kDuration) == 20);
  CHECK(motion.Done(1000 + ScrollMotion::kDuration));
  CHECK(motion.At(9999) == 20);
}

TEST_CASE("a glide can be sent further before it ends") {
  ScrollMotion motion;
  motion.Start(0, 80, 0);
  const double now = 50;
  const double at = motion.At(now);
  motion.Start(at, motion.Target() + 80, now);
  CHECK(motion.At(now) == at);
  CHECK(motion.At(now + ScrollMotion::kDuration) == 160);
}
