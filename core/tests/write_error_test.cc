// What cannot be written says why in words for people.

#include <filesystem>
#include <string>
#include <system_error>

#include <catch2/catch_test_macros.hpp>

#include "mandua/files.h"

#include "test_directory.h"

namespace {

using mandua::WriteError;

std::string Why(std::errc code) {
  return WriteError("a.md", std::make_error_code(code)).what();
}

TEST_CASE("why a file cannot be written is told in plain words") {
  CHECK(Why(std::errc::no_space_on_device) == "the disk is full");
  CHECK(Why(std::errc::permission_denied) == "its folder cannot be written to");
  CHECK(Why(std::errc::read_only_file_system) ==
        "its folder cannot be written to");
  CHECK(Why(std::errc::no_such_file_or_directory) == "its folder is not there");
  CHECK(mandua::NotSaved("home/Plan", "the disk is full") ==
        "Plan is not saved: the disk is full. Trying again…");
}

#ifndef _WIN32
TEST_CASE("a folder that lets nothing be written leaves the file as it was") {
  const TemporaryDirectory folder;
  const auto file = folder.Path() / "a.md";
  mandua::WriteFileAtomically(file, "before");
  std::filesystem::permissions(
      folder.Path(),
      std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec);
  std::string why;
  try {
    mandua::WriteFileAtomically(file, "after");
  } catch (const WriteError& error) {
    why = error.what();
  }
  std::filesystem::permissions(folder.Path(),
                               std::filesystem::perms::owner_all);
  CHECK(why == "its folder cannot be written to");
  CHECK(std::filesystem::file_size(file) == 6);
}
#endif

}  // namespace
