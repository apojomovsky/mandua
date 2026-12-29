#pragma once

#include <filesystem>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>

/** @brief Whether only its owner can use a file or folder.
 *
 * The permissions of the library say nothing on Windows, where what is in the
 * folder of a person is already closed to the others.
 */
inline bool IsPrivate([[maybe_unused]] const std::filesystem::path& path) {
#ifdef _WIN32
  return std::filesystem::exists(path);
#else
  using std::filesystem::perms;
  return (std::filesystem::status(path).permissions() &
          (perms::group_all | perms::others_all)) == perms::none;
#endif
}

class TemporaryDirectory {
 public:
  TemporaryDirectory() {
    std::random_device random;
    for (int attempt = 0; attempt < 32; ++attempt) {
      path_ = std::filesystem::temp_directory_path() /
              ("mandua-test-" + std::to_string(random()) + "-" +
               std::to_string(random()));
      if (std::filesystem::create_directory(path_)) return;
    }
    throw std::runtime_error("Cannot create isolated test directory");
  }
  ~TemporaryDirectory() {
#ifdef _WIN32
    // Something else, such as an antivirus, may still be reading a file, and
    // this would end all the tests.
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
#else
    std::filesystem::remove_all(path_);
#endif
  }
  const std::filesystem::path& Path() const { return path_; }

 private:
  std::filesystem::path path_;
};
