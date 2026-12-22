#pragma once

#include <filesystem>
#include <random>
#include <stdexcept>
#include <string>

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
  ~TemporaryDirectory() { std::filesystem::remove_all(path_); }
  const std::filesystem::path& path() const { return path_; }

 private:
  std::filesystem::path path_;
};
