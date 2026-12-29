#include "mandua/about.h"

#include <algorithm>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mandua/language.h"

TEST_CASE("the build describes itself") {
  const auto build = mandua::AboutBuild();
  REQUIRE_FALSE(build.version.empty());
  REQUIRE_FALSE(build.commit.empty());
  // Only the number, and not where it was made.
  CHECK(build.compiler.size() < 20);
  REQUIRE_FALSE(build.type.empty());
  REQUIRE_FALSE(build.compiler.empty());
}

TEST_CASE("it is made with a heart, in both languages") {
  CHECK(mandua::MadeInParaguay() == "Made with \u2665 in Paraguay");
  mandua::Speak("es");
  const auto spanish = mandua::MadeInParaguay();
  mandua::Speak("en");
  CHECK(spanish == "Hecho con \u2665 en Paraguay");
}

TEST_CASE("every bundled library has a version") {
  const auto libraries = mandua::BundledLibraries();
  for (const auto* name : {"cpp-httplib", "libsodium", "md4c", "nlohmann-json",
                           "openssl", "sqlite3", "dtl"}) {
    INFO(name);
    const auto found = std::find_if(libraries.begin(), libraries.end(),
                                    [&](const auto& library) {
                                      return library.name == name;
                                    });
    REQUIRE(found != libraries.end());
    REQUIRE(found->version.find_first_of("0123456789") == 0);
  }
  REQUIRE(std::none_of(libraries.begin(), libraries.end(), [](const auto& l) {
    return l.name == "catch2" || l.name.starts_with("vcpkg");
  }));
}
