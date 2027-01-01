#include "mandua/qr.h"

#include <string>

#include <catch2/catch_test_macros.hpp>

TEST_CASE("qr: a code has its three corners and a margin") {
  const mandua::QrCode code("https://example.org/#" + std::string(53, 'A'));
  const int last = code.Size() - 1;
  CHECK(code.Size() >= 21);
  // A dark square of seven with a light one inside, in all corners but one.
  for (const auto& [x, y] : {std::pair{0, 0}, {last - 6, 0}, {0, last - 6}}) {
    for (int i = 0; i < 7; ++i) {
      CHECK(code.IsDark(x + i, y));
      CHECK(code.IsDark(x, y + i));
    }
    CHECK_FALSE(code.IsDark(x + 1, y + 1));
    CHECK(code.IsDark(x + 3, y + 3));
  }
  CHECK_FALSE(code.IsDark(-1, 0));
  CHECK_FALSE(code.IsDark(0, last + 1));
}

TEST_CASE("qr: a text that is too long is refused") {
  CHECK_THROWS(mandua::QrCode(std::string(5000, 'a')));
}
