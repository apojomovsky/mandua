#include "mandua/saving_pause.h"

#include <chrono>

#include <catch2/catch_test_macros.hpp>

using mandua::SavingPause;
using std::chrono::milliseconds;

TEST_CASE("What is typed is saved after a pause") {
  SavingPause pause;
  const SavingPause::Clock::time_point start{};
  CHECK(pause.Typed(800, start) == 800);
  CHECK(pause.Typed(800, start + milliseconds(500)) == 800);
}

TEST_CASE("Typing without a pause does not put off saving for ever") {
  SavingPause pause;
  const SavingPause::Clock::time_point start{};
  CHECK(pause.Typed(800, start) == 800);
  CHECK(pause.Typed(800, start + milliseconds(4600)) == 400);
  CHECK(pause.Typed(800, start + milliseconds(9000)) == 1);
  pause.Passed();
  CHECK(pause.Typed(800, start + milliseconds(9100)) == 800);
}

TEST_CASE("A longer pause that somebody chose is respected") {
  SavingPause pause;
  const SavingPause::Clock::time_point start{};
  CHECK(pause.Typed(10000, start) == 10000);
  CHECK(pause.Typed(10000, start + milliseconds(4000)) == 6000);
}
