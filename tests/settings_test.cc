#include "mandua/settings.h"

#include <filesystem>
#include <fstream>

#include <catch2/catch_test_macros.hpp>

#include "test_directory.h"

TEST_CASE("Settings default to Vim mode off and persist") {
  TemporaryDirectory directory;
  const auto root = directory.Path();
  CHECK_FALSE(mandua::LoadSettings(root).vim_mode);
  mandua::SaveSettings(root, {/*vim_mode=*/true});
  CHECK(mandua::LoadSettings(root).vim_mode);
  mandua::SaveSettings(root, {/*vim_mode=*/false});
  CHECK_FALSE(mandua::LoadSettings(root).vim_mode);
}

TEST_CASE("Settings ignore lines they do not understand") {
  TemporaryDirectory directory;
  const auto root = directory.Path();
  std::filesystem::create_directories(root / ".mandua");
  std::ofstream(root / ".mandua/settings") << "theme=x\nvim=on\r\n\n";
  CHECK(mandua::LoadSettings(root).vim_mode);
}
