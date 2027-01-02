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
TEST_CASE("builds are told apart by version and then by time") {
  using mandua::IsOlderBuild;
  CHECK(IsOlderBuild("0.1.9 1798761600", "0.2.0 1798000000"));
  CHECK(IsOlderBuild("0.2.0 1798761600", "0.2.0 1798761601"));
  CHECK_FALSE(IsOlderBuild("0.2.0 1798761600", "0.2.0 1798761600"));
  CHECK_FALSE(IsOlderBuild("0.10.0 1", "0.9.0 2"));
  // What cannot be read offers nothing.
  for (const auto* wrong :
       {"", "0.2", "0.2.0", "0.2.0 ", "0.2.0 1 ", "-1.2.0 1", "a.b.c 1",
        "99999999999999999999.0.0 1"}) {
    INFO(wrong);
    CHECK_FALSE(IsOlderBuild(wrong, "9.0.0 1"));
    CHECK_FALSE(IsOlderBuild("0.0.1 1", wrong));
  }
  CHECK(IsOlderBuild("0.0.0 1", mandua::BuildStamp()));
}
